// Cliente mínimo da API do Asaas (só o que a função carrinho usa). Chave e URL vêm dos secrets da função.
// Documentação: https://docs.asaas.com (cabeçalhos access_token e User-Agent são obrigatórios).

export class ErroAsaas extends Error {
  constructor(readonly status: number, readonly corpo: unknown) {
    super(`Asaas respondeu ${status}`);
  }
}

const TEMPO_MAXIMO_MS = 10_000;

function config() {
  const chave = Deno.env.get("ASAAS_API_KEY");
  const base = (Deno.env.get("ASAAS_BASE_URL") ?? "https://api.asaas.com/v3").replace(/\/+$/, "");
  const cliente = Deno.env.get("ASAAS_CLIENTE_ID");
  if (!chave || !cliente) throw new Error("faltam os secrets ASAAS_API_KEY / ASAAS_CLIENTE_ID");
  return { chave, base, cliente };
}

async function pedir(metodo: string, caminho: string, corpo?: unknown): Promise<Record<string, unknown>> {
  const { chave, base } = config();
  const headers: Record<string, string> = { access_token: chave, "User-Agent": "SmartCart/1.0 (Supabase Edge Function)" };
  if (corpo !== undefined) headers["Content-Type"] = "application/json";
  const r = await fetch(base + caminho, {
    method: metodo,
    headers,
    body: corpo === undefined ? undefined : JSON.stringify(corpo), // GET sem corpo (senão o Asaas pode dar 403)
    signal: AbortSignal.timeout(TEMPO_MAXIMO_MS),
  });
  const texto = await r.text();
  let dados: unknown = null;
  try {
    dados = texto ? JSON.parse(texto) : null;
  } catch {
    dados = texto.slice(0, 300);
  }
  if (!r.ok) throw new ErroAsaas(r.status, dados);
  return (dados ?? {}) as Record<string, unknown>;
}

/** Cria a cobrança PIX. Devolve o id do Asaas (pay_...). */
export async function criarCobranca(p: { valor: number; vencimento: string; vendaId: string; descricao: string }) {
  const r = await pedir("POST", "/payments", {
    customer: config().cliente,
    billingType: "PIX",
    value: p.valor,
    dueDate: p.vencimento,
    externalReference: p.vendaId,
    description: p.descricao,
  });
  return r.id as string;
}

/** Código "copia e cola" do PIX e a validade informada pelo Asaas. */
export async function qrCode(pagamentoId: string) {
  const r = await pedir("GET", `/payments/${encodeURIComponent(pagamentoId)}/pixQrCode`);
  return { payload: r.payload as string, expirationDate: r.expirationDate };
}

/** Estado atual da cobrança ({status, deleted}). */
export async function consultar(pagamentoId: string) {
  return await pedir("GET", `/payments/${encodeURIComponent(pagamentoId)}`);
}

/** Remove a cobrança (o QR deixa de valer). Cobrança que não existe mais conta como removida. */
export async function remover(pagamentoId: string): Promise<void> {
  try {
    await pedir("DELETE", `/payments/${encodeURIComponent(pagamentoId)}`);
  } catch (e) {
    if (e instanceof ErroAsaas && e.status === 404) return;
    throw e;
  }
}

/** Cobrança já criada para esta venda (ex.: o pedido anterior caiu no meio), ou null. */
export async function buscarPorVenda(vendaId: string): Promise<string | null> {
  const r = await pedir("GET", `/payments?externalReference=${encodeURIComponent(vendaId)}&limit=10`);
  const lista = (r.data ?? []) as { id: string; deleted?: boolean }[];
  return lista.find((p) => !p.deleted)?.id ?? null;
}
