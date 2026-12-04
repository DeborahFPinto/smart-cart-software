// Edge Function "carrinho": a única porta do carrinho para o servidor (contrato: seção 4.1 do docs/PLANO_SOFTWARE.md).
//   GET  /catalogo?versao=N   produtos ativos e tags; 304 se N já é a versão atual
//   POST /status              {"bateria", "fw", "tags_desconhecidas"} -> {"ok": true}
// Autenticação: só o cabeçalho x-carrinho-token (verify_jwt = false, ajuste A2). O banco guarda o SHA-256 do token.
// Acessa o banco com a chave secreta (passa por cima do RLS); a lógica testável fica em logica.ts.
import { createClient } from "jsr:@supabase/supabase-js@2";
import {
  caminhoDaRota,
  erro,
  ErroApi,
  escolherRota,
  hashToken,
  json,
  lerJson,
  lerStatus,
  lerToken,
  lerVersao,
  naoMudou,
} from "./logica.ts";

function chaveSecreta(): string {
  const novas = Deno.env.get("SUPABASE_SECRET_KEYS"); // chaves novas: {"default": "sb_secret_..."}
  if (novas) {
    try {
      const k = JSON.parse(novas)?.default;
      if (typeof k === "string" && k) return k;
    } catch { /* cai na chave antiga */ }
  }
  const antiga = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY");
  if (antiga) return antiga;
  throw new Error("sem chave secreta do Supabase no ambiente");
}

const db = createClient(Deno.env.get("SUPABASE_URL")!, chaveSecreta(), {
  auth: { persistSession: false, autoRefreshToken: false },
});

/** Id do carrinho dono do token; 401 se não houver. */
async function autenticar(req: Request): Promise<string> {
  const token = lerToken(req.headers);
  if (!token) throw new ErroApi(401, "token ausente");
  const { data, error } = await db.from("carrinhos").select("id").eq("token_hash", await hashToken(token)).maybeSingle();
  if (error) throw error;
  if (!data) throw new ErroApi(401, "token invalido");
  return data.id as string;
}

Deno.serve(async (req) => {
  try {
    const url = new URL(req.url);
    const rota = escolherRota(req.method, caminhoDaRota(url.pathname));
    const carrinho = await autenticar(req);

    if (rota === "catalogo") {
      const versao = lerVersao(url.searchParams);
      const { data, error } = await db.rpc("catalogo_atual", { p_versao: versao });
      if (error) throw error;
      return data === null ? naoMudou() : json(200, data);
    }

    // rota === "status"
    const s = lerStatus(await lerJson(req));
    const { error } = await db.rpc("carrinho_status", {
      p_carrinho: carrinho,
      p_bateria: s.bateria,
      p_fw: s.fw,
      p_epcs: s.epcs,
    });
    if (error) throw error;
    return json(200, { ok: true });
  } catch (e) {
    if (e instanceof ErroApi) return erro(e.status, e.message);
    console.error(e);
    return erro(500, "erro no servidor");
  }
});
