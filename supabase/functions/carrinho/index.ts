// Edge Function "carrinho": a única porta do carrinho para o servidor (contrato: seção 4.1 do docs/PLANO_SOFTWARE.md).
//   GET    /catalogo?versao=N   produtos ativos e tags; 304 se N já é a versão atual
//   POST   /status              {"bateria", "fw", "tags_desconhecidas"} -> {"ok": true}
//   POST   /cobranca            {"sessao", "itens"} -> {"venda_id", "valor", "status", "pix_payload", "expira_em"}
//   GET    /cobranca/{id}       {"status"}
//   DELETE /cobranca/{id}       {"status": "cancelado"} (409 se já pago)
// Autenticação: só o cabeçalho x-carrinho-token (verify_jwt = false, ajuste A2). O banco guarda o SHA-256 do token.
// Acessa o banco com a chave secreta (passa por cima do RLS); a lógica testável fica em logica.ts e ../_shared/.
import { createClient } from "jsr:@supabase/supabase-js@2";
import { chaveSecretaSupabase } from "../_shared/http.ts";
import { origensPermitidas, type Situacao, situacaoDoPagamento } from "../_shared/asaas.ts";
import * as asaas from "./asaas.ts";
import {
  caminhoDaRota,
  erro,
  ErroApi,
  erroDoAsaas,
  erroDoBanco,
  escolherRota,
  expiracao,
  hashToken,
  hojeEmSaoPaulo,
  INTERVALO_VERIFICACAO_MS,
  json,
  lerCobranca,
  lerJson,
  lerStatus,
  lerToken,
  lerVersao,
  type PedidoCobranca,
  reais,
  totalDaCompra,
  VALOR_MINIMO_PIX,
} from "./logica.ts";

const db = createClient(Deno.env.get("SUPABASE_URL")!, chaveSecretaSupabase(), {
  auth: { persistSession: false, autoRefreshToken: false },
});

interface Venda {
  id: string;
  carrinho_id: string;
  status: "aguardando" | "pago" | "cancelado" | "expirado";
  total: number;
  asaas_payment_id: string | null;
  pix_payload: string | null;
  expira_em: string | null;
}

/** Erro do banco: os SQLSTATE próprios viram 400/409; o resto é erro do servidor. */
function falhaDoBanco(e: { code?: string; message?: string }): Error {
  return erroDoBanco(e) ?? new Error(`banco: ${e.code} ${e.message}`);
}

/** Id do carrinho dono do token; 401 se não houver. */
async function autenticar(req: Request): Promise<string> {
  const token = lerToken(req.headers);
  if (!token) throw new ErroApi(401, "token ausente");
  const { data, error } = await db.from("carrinhos").select("id").eq("token_hash", await hashToken(token)).maybeSingle();
  if (error) throw falhaDoBanco(error);
  if (!data) throw new ErroApi(401, "token invalido");
  return data.id as string;
}

// ------------------------------------------------------------------------------------------------- vendas
async function carregarVenda(carrinho: string, id: string): Promise<Venda> {
  const { data, error } = await db.from("vendas").select("*").eq("id", id).eq("carrinho_id", carrinho).maybeSingle();
  if (error) throw falhaDoBanco(error);
  if (!data) throw new ErroApi(404, "venda inexistente");
  return data as Venda;
}

/** Muda o status se a transição é permitida (idempotente). Devolve a venda como ficou. */
async function mudarStatus(id: string, s: Situacao): Promise<Venda> {
  const { data, error } = await db.from("vendas").update({ status: s }).eq("id", id)
    .in("status", origensPermitidas(s)).select("*").maybeSingle();
  if (error) throw falhaDoBanco(error);
  if (data) return data as Venda;
  const atual = await db.from("vendas").select("*").eq("id", id).single(); // outro pedido chegou antes
  if (atual.error) throw falhaDoBanco(atual.error);
  return atual.data as Venda;
}

function resposta(v: Venda) {
  return { venda_id: v.id, valor: v.total, status: v.status, pix_payload: v.pix_payload, expira_em: v.expira_em };
}

// ------------------------------------------------------------------------------------------------- rotas
async function criarCobranca(carrinho: string, pedido: PedidoCobranca): Promise<Response> {
  // O Asaas recusa PIX abaixo de R$ 5,00: confere antes de criar a venda (sem deixar venda cancelada à toa).
  const ids = pedido.itens.map((i) => i.produto);
  const precos = await db.from("produtos").select("id, preco").in("id", ids).eq("ativo", true);
  if (precos.error) throw falhaDoBanco(precos.error);
  const total = totalDaCompra(pedido.itens, new Map(precos.data.map((p) => [Number(p.id), p.preco as number])));
  if (precos.data.length === ids.length && total < VALOR_MINIMO_PIX) {
    throw new ErroApi(409, "valor minimo do pix: R$ 5,00", { minimo: VALOR_MINIMO_PIX });
  }

  const { data, error } = await db.rpc("criar_venda", {
    p_sessao: pedido.sessao,
    p_carrinho: carrinho,
    p_itens: pedido.itens,
  });
  if (error) throw falhaDoBanco(error);
  const venda = data.venda as Venda;
  if (venda.status !== "aguardando" || venda.pix_payload) return json(200, resposta(venda)); // mesma sessão

  // Venda nova (ou pedido anterior que caiu no meio): cria ou reaproveita a cobrança no Asaas.
  let pid = venda.asaas_payment_id;
  try {
    if (!pid && !data.nova) pid = await asaas.buscarPorVenda(venda.id);
    if (!pid) {
      pid = await asaas.criarCobranca({
        valor: reais(venda.total),
        vencimento: hojeEmSaoPaulo(new Date()),
        vendaId: venda.id,
        descricao: `SmartCart ${carrinho} - compra ${venda.id.slice(0, 8)}`,
      });
    }
    const salvo = await db.from("vendas").update({ asaas_payment_id: pid }).eq("id", venda.id);
    if (salvo.error) throw falhaDoBanco(salvo.error);

    const qr = await asaas.qrCode(pid);
    const { data: final, error: e2 } = await db.from("vendas")
      .update({ pix_payload: qr.payload, expira_em: expiracao(new Date(), qr.expirationDate).toISOString() })
      .eq("id", venda.id).select("*").single();
    if (e2) throw falhaDoBanco(e2);
    console.log(`cobranca criada: venda ${venda.id} ${pid} ${venda.total} centavos`);
    return json(200, resposta(final as Venda));
  } catch (e) {
    // Não deu: cancela a venda (e a cobrança, se chegou a existir). O carrinho tenta de novo com outra sessão.
    console.error(`falha ao criar cobranca da venda ${venda.id}:`, e instanceof asaas.ErroAsaas ? JSON.stringify(e.corpo) : e);
    if (pid) await asaas.remover(pid).catch((x) => console.error("falha ao remover cobranca", pid, x));
    await db.from("vendas").update({ status: "cancelado" }).eq("id", venda.id).eq("status", "aguardando");
    if (e instanceof asaas.ErroAsaas) throw erroDoAsaas(e.status, e.corpo);
    if (e instanceof ErroApi) throw e;
    throw new ErroApi(502, "falha no pix, tente de novo");
  }
}

/** Venda aguardando: consulta o Asaas (no máximo a cada 15 s) e expira se passou da validade. */
async function atualizarAguardando(v: Venda): Promise<Venda> {
  const agora = new Date();
  if (v.asaas_payment_id) {
    const limite = new Date(agora.getTime() - INTERVALO_VERIFICACAO_MS).toISOString();
    const { data: vez } = await db.from("vendas").update({ verificado_em: agora.toISOString() })
      .eq("id", v.id).eq("status", "aguardando")
      .or(`verificado_em.is.null,verificado_em.lt."${limite}"`).select("id");
    if (vez?.length) {
      try {
        const s = situacaoDoPagamento(await asaas.consultar(v.asaas_payment_id));
        if (s) v = await mudarStatus(v.id, s);
      } catch (e) {
        console.error(`falha ao consultar ${v.asaas_payment_id}:`, e instanceof asaas.ErroAsaas ? e.status : e);
      }
    }
  }
  if (v.status === "aguardando" && v.expira_em && new Date(v.expira_em) <= agora) {
    v = await mudarStatus(v.id, "expirado");
    if (v.status === "expirado" && v.asaas_payment_id) {
      await asaas.remover(v.asaas_payment_id).catch((e) => console.error("falha ao remover cobranca expirada", e));
    }
  }
  return v;
}

async function verCobranca(carrinho: string, id: string): Promise<Response> {
  let v = await carregarVenda(carrinho, id);
  if (v.status === "aguardando") v = await atualizarAguardando(v);
  return json(200, { status: v.status });
}

async function cancelarCobranca(carrinho: string, id: string): Promise<Response> {
  let v = await carregarVenda(carrinho, id);
  if (v.status === "aguardando") {
    if (v.asaas_payment_id) {
      try {
        await asaas.remover(v.asaas_payment_id);
      } catch (e) {
        // O Asaas não deixa remover cobrança paga: confere antes de dizer que falhou.
        const p = await asaas.consultar(v.asaas_payment_id).catch(() => null);
        if (p && situacaoDoPagamento(p) === "pago") v = await mudarStatus(v.id, "pago");
        else {
          console.error(`falha ao remover ${v.asaas_payment_id}:`, e instanceof asaas.ErroAsaas ? JSON.stringify(e.corpo) : e);
          throw new ErroApi(502, "falha ao cancelar, tente de novo");
        }
      }
    }
    if (v.status === "aguardando") v = await mudarStatus(v.id, "cancelado");
  }
  if (v.status === "pago") throw new ErroApi(409, "venda ja paga", { status: "pago" });
  return json(200, { status: v.status });
}

Deno.serve(async (req) => {
  try {
    const url = new URL(req.url);
    const rota = escolherRota(req.method, caminhoDaRota(url.pathname));
    const carrinho = await autenticar(req);

    switch (rota.nome) {
      case "catalogo": {
        const versao = lerVersao(url.searchParams);
        const { data, error } = await db.rpc("catalogo_atual", { p_versao: versao });
        if (error) throw falhaDoBanco(error);
        return data === null ? new Response(null, { status: 304 }) : json(200, data);
      }
      case "status": {
        const s = lerStatus(await lerJson(req));
        const { error } = await db.rpc("carrinho_status", {
          p_carrinho: carrinho,
          p_bateria: s.bateria,
          p_fw: s.fw,
          p_epcs: s.epcs,
        });
        if (error) throw falhaDoBanco(error);
        return json(200, { ok: true });
      }
      case "criar_cobranca":
        return await criarCobranca(carrinho, lerCobranca(await lerJson(req)));
      case "ver_cobranca":
        return await verCobranca(carrinho, rota.id);
      case "cancelar_cobranca":
        return await cancelarCobranca(carrinho, rota.id);
    }
  } catch (e) {
    if (e instanceof ErroApi) return erro(e.status, e.message, e.extra);
    console.error(e);
    return erro(500, "erro no servidor");
  }
});
