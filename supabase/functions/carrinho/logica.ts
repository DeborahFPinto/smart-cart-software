// Lógica da API do carrinho SEM acesso à rede nem ao banco (testada em supabase/functions/testes/).
// Contrato: seção 4.1 do docs/PLANO_SOFTWARE.md. Mensagens de erro curtas e sem acento (aparecem na tela do carrinho).
import { ErroApi } from "../_shared/http.ts";

export { erro, ErroApi, json, LIMITE_CORPO, lerJson } from "../_shared/http.ts";

export const LIMITE_EPCS = 50; // EPCs desconhecidos aceitos por chamada de /status
export const MAX_ITENS = 48; // produtos diferentes numa compra
export const MAX_QTD = 99; // unidades de um produto
export const VALOR_MINIMO_PIX = 500; // centavos: o Asaas recusa cobrança abaixo de R$ 5,00
export const VALIDADE_PIX_MS = 15 * 60 * 1000; // o QR vale 15 min (ou menos, se o Asaas disser)
export const INTERVALO_VERIFICACAO_MS = 15 * 1000; // consulta ao Asaas no GET, no máximo a cada 15 s
const EPC = /^[0-9A-F]{24}$/;
const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/;

export type Rota =
  | { nome: "catalogo" }
  | { nome: "status" }
  | { nome: "criar_cobranca" }
  | { nome: "ver_cobranca"; id: string }
  | { nome: "cancelar_cobranca"; id: string };

/** Parte do caminho depois do nome da função: "/carrinho/catalogo" ou "/functions/v1/carrinho/catalogo" -> "/catalogo". */
export function caminhoDaRota(pathname: string): string {
  const partes = pathname.split("/").filter((p) => p !== "");
  const i = partes.indexOf("carrinho");
  const resto = i >= 0 ? partes.slice(i + 1) : partes;
  return "/" + resto.join("/");
}

/** Qual rota atender; 404 se o caminho não existe, 405 se o método não serve para ele, 400 se o id é inválido. */
export function escolherRota(metodo: string, caminho: string): Rota {
  const metodoErrado = () => new ErroApi(405, "metodo nao permitido");
  if (caminho === "/catalogo") {
    if (metodo !== "GET") throw metodoErrado();
    return { nome: "catalogo" };
  }
  if (caminho === "/status") {
    if (metodo !== "POST") throw metodoErrado();
    return { nome: "status" };
  }
  if (caminho === "/cobranca") {
    if (metodo !== "POST") throw metodoErrado();
    return { nome: "criar_cobranca" };
  }
  const m = caminho.match(/^\/cobranca\/([^/]+)$/);
  if (m) {
    const id = m[1].toLowerCase();
    if (metodo !== "GET" && metodo !== "DELETE") throw metodoErrado();
    if (!UUID.test(id)) throw new ErroApi(400, "id da venda invalido");
    return metodo === "GET" ? { nome: "ver_cobranca", id } : { nome: "cancelar_cobranca", id };
  }
  throw new ErroApi(404, "rota inexistente");
}

/** Token do cabeçalho x-carrinho-token (null se ausente ou vazio). */
export function lerToken(headers: Headers): string | null {
  const t = (headers.get("x-carrinho-token") ?? "").trim();
  return t === "" || t.length > 256 ? null : t;
}

/** SHA-256 em hexadecimal minúsculo (o que fica em carrinhos.token_hash). */
export async function hashToken(token: string): Promise<string> {
  const bytes = new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(token)));
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

/** ?versao=N; ausente = 0 (o carrinho ainda não tem catálogo). */
export function lerVersao(params: URLSearchParams): number {
  const v = params.get("versao");
  if (v === null || v === "") return 0;
  if (!/^[0-9]{1,15}$/.test(v)) throw new ErroApi(400, "versao invalida");
  return Number(v);
}

export interface Status {
  bateria: number | null;
  fw: string | null;
  epcs: string[];
}

/** Valida o corpo de POST /status. EPC inválido é ignorado; repetidos contam uma vez; no máximo LIMITE_EPCS. */
export function lerStatus(corpo: unknown): Status {
  if (typeof corpo !== "object" || corpo === null || Array.isArray(corpo)) throw new ErroApi(400, "corpo deve ser um objeto");
  const c = corpo as Record<string, unknown>;

  let bateria: number | null = null;
  if (c.bateria !== undefined && c.bateria !== null) {
    if (typeof c.bateria !== "number" || !Number.isInteger(c.bateria) || c.bateria < 0 || c.bateria > 100) {
      throw new ErroApi(400, "bateria deve ser inteiro de 0 a 100");
    }
    bateria = c.bateria;
  }

  let fw: string | null = null;
  if (c.fw !== undefined && c.fw !== null) {
    if (typeof c.fw !== "string" || !/^[\x20-\x7e]{1,32}$/.test(c.fw)) throw new ErroApi(400, "fw invalido");
    fw = c.fw;
  }

  const epcs: string[] = [];
  if (c.tags_desconhecidas !== undefined && c.tags_desconhecidas !== null) {
    if (!Array.isArray(c.tags_desconhecidas)) throw new ErroApi(400, "tags_desconhecidas deve ser uma lista");
    for (const item of c.tags_desconhecidas) {
      if (typeof item !== "string") continue;
      const epc = item.trim().toUpperCase();
      if (EPC.test(epc) && !epcs.includes(epc)) epcs.push(epc);
      if (epcs.length === LIMITE_EPCS) break;
    }
  }
  return { bateria, fw, epcs };
}

export interface PedidoCobranca {
  sessao: string;
  itens: { produto: number; qtd: number }[];
}

/** Valida o corpo de POST /cobranca: sessão UUID, 1 a 48 itens, qtd 1 a 99, sem produto repetido. */
export function lerCobranca(corpo: unknown): PedidoCobranca {
  if (typeof corpo !== "object" || corpo === null || Array.isArray(corpo)) throw new ErroApi(400, "corpo deve ser um objeto");
  const c = corpo as Record<string, unknown>;
  if (typeof c.sessao !== "string" || !UUID.test(c.sessao.toLowerCase())) throw new ErroApi(400, "sessao invalida");
  if (!Array.isArray(c.itens) || c.itens.length === 0) throw new ErroApi(400, "carrinho vazio");
  if (c.itens.length > MAX_ITENS) throw new ErroApi(400, "itens demais");
  const itens: { produto: number; qtd: number }[] = [];
  for (const item of c.itens) {
    const i = item as Record<string, unknown>;
    if (typeof i !== "object" || i === null || !Number.isSafeInteger(i.produto) || (i.produto as number) <= 0) {
      throw new ErroApi(400, "produto invalido");
    }
    if (!Number.isInteger(i.qtd) || (i.qtd as number) < 1 || (i.qtd as number) > MAX_QTD) {
      throw new ErroApi(400, "quantidade deve ser de 1 a 99");
    }
    if (itens.some((x) => x.produto === i.produto)) throw new ErroApi(400, "produto repetido");
    itens.push({ produto: i.produto as number, qtd: i.qtd as number });
  }
  return { sessao: c.sessao.toLowerCase(), itens };
}

/** Data de hoje em São Paulo, "AAAA-MM-DD" (vencimento da cobrança). */
export function hojeEmSaoPaulo(agora: Date): string {
  return new Intl.DateTimeFormat("en-CA", { timeZone: "America/Sao_Paulo" }).format(agora);
}

/** Centavos -> reais, como o Asaas espera no campo value (1098 -> 10.98). */
export function reais(centavos: number): number {
  return Math.round(centavos) / 100;
}

/**
 * Até quando o QR vale: 15 min a partir de agora ou o expirationDate do Asaas, o que vier primeiro.
 * O Asaas manda "AAAA-MM-DD HH:MM:SS" no horário de Brasília (sem fuso).
 */
export function expiracao(agora: Date, expirationDate: unknown): Date {
  const nossa = new Date(agora.getTime() + VALIDADE_PIX_MS);
  if (typeof expirationDate !== "string") return nossa;
  const m = expirationDate.match(/^(\d{4}-\d{2}-\d{2})[ T](\d{2}:\d{2}:\d{2})$/);
  if (!m) return nossa;
  const doAsaas = new Date(`${m[1]}T${m[2]}-03:00`);
  return isNaN(doAsaas.getTime()) || doAsaas >= nossa ? nossa : doAsaas;
}

/** Total da compra (centavos) com os preços dados; produto sem preço conhecido conta 0 (o banco recusa depois). */
export function totalDaCompra(itens: { produto: number; qtd: number }[], precos: Map<number, number>): number {
  return itens.reduce((s, i) => s + (precos.get(i.produto) ?? 0) * i.qtd, 0);
}

/** Erro do banco -> resposta: SQLSTATE SC400/SC409 viram 400/409 com a mensagem da função SQL. */
export function erroDoBanco(e: { code?: string; message?: string }): ErroApi | null {
  if (e.code === "SC400") return new ErroApi(400, e.message ?? "pedido invalido");
  if (e.code === "SC409") return new ErroApi(409, e.message ?? "pedido recusado");
  return null;
}

/** Erro do Asaas ao criar a cobrança: valor fora do permitido vira 409 (o carrinho mostra); o resto, 502. */
export function erroDoAsaas(status: number, corpo: unknown): ErroApi {
  const descricoes = ((corpo as { errors?: { description?: unknown }[] })?.errors ?? [])
    .map((e) => String(e?.description ?? ""))
    .join(" ")
    .toLowerCase()
    .normalize("NFD")
    .replace(/[̀-ͯ]/g, "");
  if (status === 400 && /valor|value/.test(descricoes) && /menor|maior|minimo|maximo|minimum|maximum|inferior|superior/.test(descricoes)) {
    return new ErroApi(409, "valor fora do limite do pix");
  }
  return new ErroApi(502, "falha no pix, tente de novo");
}
