// Lógica da API do carrinho SEM acesso à rede nem ao banco (testada em supabase/functions/testes/).
// Contrato: seção 4.1 do docs/PLANO_SOFTWARE.md. Mensagens de erro curtas e sem acento (aparecem na tela do carrinho).

export const LIMITE_EPCS = 50; // EPCs desconhecidos aceitos por chamada de /status
export const LIMITE_CORPO = 16 * 1024; // bytes
const EPC = /^[0-9A-F]{24}$/;

/** Erro que vira resposta HTTP `{"erro": mensagem}`. */
export class ErroApi extends Error {
  constructor(readonly status: number, mensagem: string) {
    super(mensagem);
  }
}

export type Rota = "catalogo" | "status";

/** Parte do caminho depois do nome da função: "/carrinho/catalogo" ou "/functions/v1/carrinho/catalogo" -> "/catalogo". */
export function caminhoDaRota(pathname: string): string {
  const partes = pathname.split("/").filter((p) => p !== "");
  const i = partes.indexOf("carrinho");
  const resto = i >= 0 ? partes.slice(i + 1) : partes;
  return "/" + resto.join("/");
}

/** Qual rota atender; 404 se o caminho não existe, 405 se o método não serve para ele. */
export function escolherRota(metodo: string, caminho: string): Rota {
  const rotas: Record<string, [string, Rota]> = {
    "/catalogo": ["GET", "catalogo"],
    "/status": ["POST", "status"],
  };
  const r = rotas[caminho];
  if (!r) throw new ErroApi(404, "rota inexistente");
  if (metodo !== r[0]) throw new ErroApi(405, "metodo nao permitido");
  return r[1];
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

export function json(status: number, corpo: unknown): Response {
  return new Response(JSON.stringify(corpo), {
    status,
    headers: { "Content-Type": "application/json; charset=utf-8" },
  });
}

export function erro(status: number, mensagem: string): Response {
  return json(status, { erro: mensagem });
}

export function naoMudou(): Response {
  return new Response(null, { status: 304 });
}
