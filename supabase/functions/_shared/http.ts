// Partes de HTTP usadas pelas duas funções (carrinho e asaas-webhook). Sem acesso à rede.

export const LIMITE_CORPO = 16 * 1024; // bytes

/** Erro que vira resposta HTTP `{"erro": mensagem, ...extra}`. Mensagem curta e sem acento (vai para a tela). */
export class ErroApi extends Error {
  constructor(readonly status: number, mensagem: string, readonly extra: Record<string, unknown> = {}) {
    super(mensagem);
  }
}

export function json(status: number, corpo: unknown): Response {
  return new Response(JSON.stringify(corpo), {
    status,
    headers: { "Content-Type": "application/json; charset=utf-8" },
  });
}

export function erro(status: number, mensagem: string, extra: Record<string, unknown> = {}): Response {
  return json(status, { erro: mensagem, ...extra });
}

/** Lê o corpo JSON da requisição (400 se grande demais ou mal formado). */
export async function lerJson(req: Request): Promise<unknown> {
  const texto = await req.text();
  if (new TextEncoder().encode(texto).length > LIMITE_CORPO) throw new ErroApi(400, "corpo grande demais");
  try {
    return JSON.parse(texto);
  } catch {
    throw new ErroApi(400, "json invalido");
  }
}

/** Compara dois segredos sem vazar, pelo tempo, onde eles diferem. */
export function iguaisSemPressa(a: string, b: string): boolean {
  const x = new TextEncoder().encode(a);
  const y = new TextEncoder().encode(b);
  let dif = x.length ^ y.length;
  for (let i = 0; i < Math.max(x.length, y.length); i++) dif |= (x[i] ?? 0) ^ (y[i] ?? 0);
  return dif === 0;
}

/** Chave secreta do Supabase no ambiente da função (chaves novas ou, se não houver, a service_role antiga). */
export function chaveSecretaSupabase(): string {
  const novas = Deno.env.get("SUPABASE_SECRET_KEYS"); // {"default": "sb_secret_..."}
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
