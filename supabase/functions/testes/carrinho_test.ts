// Testes da lógica da função carrinho (sem rede).  Rodar:  npx deno test supabase/functions/testes/
import { assertEquals, assertRejects, assertThrows } from "jsr:@std/assert@1";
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
  LIMITE_CORPO,
  LIMITE_EPCS,
  lerCobranca,
  lerJson,
  lerStatus,
  lerToken,
  lerVersao,
  reais,
  totalDaCompra,
  VALIDADE_PIX_MS,
} from "../carrinho/logica.ts";

function status(fn: () => unknown): number {
  try {
    fn();
  } catch (e) {
    if (e instanceof ErroApi) return e.status;
    throw e;
  }
  return 0;
}

Deno.test("caminho: tira o prefixo até o nome da função", () => {
  assertEquals(caminhoDaRota("/carrinho/catalogo"), "/catalogo");
  assertEquals(caminhoDaRota("/functions/v1/carrinho/status"), "/status");
  assertEquals(caminhoDaRota("/carrinho"), "/");
  assertEquals(caminhoDaRota("/carrinho/catalogo/"), "/catalogo");
});

Deno.test("rota: 404 para caminho desconhecido, 405 para método errado, 400 para id inválido", () => {
  const id = "0b6f2c1e-8a8e-4c1a-9d39-6c1c2f6f9a10";
  assertEquals(escolherRota("GET", "/catalogo"), { nome: "catalogo" });
  assertEquals(escolherRota("POST", "/status"), { nome: "status" });
  assertEquals(escolherRota("POST", "/cobranca"), { nome: "criar_cobranca" });
  assertEquals(escolherRota("GET", `/cobranca/${id}`), { nome: "ver_cobranca", id });
  assertEquals(escolherRota("DELETE", `/cobranca/${id.toUpperCase()}`), { nome: "cancelar_cobranca", id });
  assertEquals(status(() => escolherRota("GET", "/")), 404);
  assertEquals(status(() => escolherRota("GET", "/nada")), 404);
  assertEquals(status(() => escolherRota("GET", `/cobranca/${id}/x`)), 404);
  assertEquals(status(() => escolherRota("POST", "/catalogo")), 405);
  assertEquals(status(() => escolherRota("GET", "/status")), 405);
  assertEquals(status(() => escolherRota("GET", "/cobranca")), 405);
  assertEquals(status(() => escolherRota("POST", `/cobranca/${id}`)), 405);
  assertEquals(status(() => escolherRota("GET", "/cobranca/123")), 400);
});

Deno.test("token: ausente, vazio ou enorme vira null", () => {
  assertEquals(lerToken(new Headers()), null);
  assertEquals(lerToken(new Headers({ "x-carrinho-token": "   " })), null);
  assertEquals(lerToken(new Headers({ "x-carrinho-token": "a".repeat(300) })), null);
  assertEquals(lerToken(new Headers({ "x-carrinho-token": " abc " })), "abc");
});

Deno.test("hash: SHA-256 em hexadecimal minúsculo (igual ao tools/novo_carrinho.py)", async () => {
  assertEquals(await hashToken("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
});

Deno.test("versao: ausente = 0, número aceito, resto 400", () => {
  assertEquals(lerVersao(new URLSearchParams("")), 0);
  assertEquals(lerVersao(new URLSearchParams("versao=")), 0);
  assertEquals(lerVersao(new URLSearchParams("versao=42")), 42);
  for (const v of ["-1", "1.5", "abc", "1e3", "9999999999999999"]) {
    assertEquals(status(() => lerVersao(new URLSearchParams({ versao: v }))), 400, v);
  }
});

Deno.test("status: corpo completo", () => {
  assertEquals(lerStatus({ bateria: 82, fw: "1.3.0", tags_desconhecidas: ["e2004717d9b06426e1820113"] }), {
    bateria: 82,
    fw: "1.3.0",
    epcs: ["E2004717D9B06426E1820113"],
  });
});

Deno.test("status: campos opcionais (bateria null até a fase 8)", () => {
  assertEquals(lerStatus({}), { bateria: null, fw: null, epcs: [] });
  assertEquals(lerStatus({ bateria: null, fw: null, tags_desconhecidas: null }), { bateria: null, fw: null, epcs: [] });
});

Deno.test("status: valores inválidos dão 400", () => {
  for (const corpo of [null, [], "x", 3, { bateria: 101 }, { bateria: -1 }, { bateria: 50.5 }, { bateria: "80" },
    { fw: 13 }, { fw: "" }, { fw: "x".repeat(33) }, { fw: "versão" }, { tags_desconhecidas: "E200" }]) {
    assertEquals(status(() => lerStatus(corpo)), 400, JSON.stringify(corpo));
  }
});

Deno.test("status: EPC inválido é ignorado, repetido conta uma vez, limite de 50", () => {
  const epc = (i: number) => i.toString(16).toUpperCase().padStart(24, "0");
  const r = lerStatus({ tags_desconhecidas: ["curto", 7, null, epc(1), epc(1).toLowerCase(), "G".repeat(24), epc(2)] });
  assertEquals(r.epcs, [epc(1), epc(2)]);

  const muitos = Array.from({ length: 80 }, (_, i) => epc(i));
  assertEquals(lerStatus({ tags_desconhecidas: muitos }).epcs.length, LIMITE_EPCS);
});

Deno.test("json: mal formado ou grande demais dá 400", async () => {
  const req = (corpo: string) => new Request("http://x/carrinho/status", { method: "POST", body: corpo });
  assertEquals(await lerJson(req('{"bateria": 1}')), { bateria: 1 });
  const e1 = await assertRejects(() => lerJson(req("{bateria")), ErroApi);
  assertEquals(e1.status, 400);
  const e2 = await assertRejects(() => lerJson(req(" ".repeat(LIMITE_CORPO + 1))), ErroApi);
  assertEquals(e2.status, 400);
});

Deno.test("erro: corpo {erro: mensagem} em JSON", async () => {
  const r = erro(401, "token invalido");
  assertEquals(r.status, 401);
  assertEquals(r.headers.get("content-type"), "application/json; charset=utf-8");
  assertEquals(await r.json(), { erro: "token invalido" });
});

Deno.test("ErroApi guarda o status", () => {
  const e = assertThrows(() => {
    throw new ErroApi(409, "x");
  }, ErroApi);
  assertEquals(e.status, 409);
});

// ------------------------------------------------------------------------------------------------- cobrança
const SESSAO = "9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f";

Deno.test("cobranca: pedido válido (sessão em maiúsculas vira minúsculas)", () => {
  assertEquals(lerCobranca({ sessao: SESSAO.toUpperCase(), itens: [{ produto: 7, qtd: 2 }, { produto: 1, qtd: 1 }] }), {
    sessao: SESSAO,
    itens: [{ produto: 7, qtd: 2 }, { produto: 1, qtd: 1 }],
  });
});

Deno.test("cobranca: pedidos inválidos dão 400", () => {
  const item = { produto: 1, qtd: 1 };
  const muitos = Array.from({ length: 49 }, (_, i) => ({ produto: i + 1, qtd: 1 }));
  for (const corpo of [null, [], { itens: [item] }, { sessao: "abc", itens: [item] }, { sessao: SESSAO },
    { sessao: SESSAO, itens: [] }, { sessao: SESSAO, itens: muitos }, { sessao: SESSAO, itens: [null] },
    { sessao: SESSAO, itens: [{ produto: 0, qtd: 1 }] }, { sessao: SESSAO, itens: [{ produto: 1.5, qtd: 1 }] },
    { sessao: SESSAO, itens: [{ produto: "1", qtd: 1 }] }, { sessao: SESSAO, itens: [{ produto: 1, qtd: 0 }] },
    { sessao: SESSAO, itens: [{ produto: 1, qtd: 100 }] }, { sessao: SESSAO, itens: [{ produto: 1 }] },
    { sessao: SESSAO, itens: [item, { produto: 1, qtd: 2 }] }]) {
    assertEquals(status(() => lerCobranca(corpo)), 400, JSON.stringify(corpo));
  }
  assertEquals(lerCobranca({ sessao: SESSAO, itens: muitos.slice(0, 48) }).itens.length, 48);
});

Deno.test("cobranca: vencimento é a data de São Paulo (UTC-3)", () => {
  assertEquals(hojeEmSaoPaulo(new Date("2026-12-04T02:30:00Z")), "2026-12-03"); // 23h30 do dia 3 em SP
  assertEquals(hojeEmSaoPaulo(new Date("2026-12-04T03:00:00Z")), "2026-12-04");
});

Deno.test("cobranca: centavos viram reais", () => {
  assertEquals(reais(1098), 10.98);
  assertEquals(reais(500), 5);
  assertEquals(reais(1), 0.01);
});

Deno.test("cobranca: QR vale 15 min ou até o expirationDate do Asaas, o que vier antes", () => {
  const agora = new Date("2026-12-04T15:00:00Z"); // 12h00 em Brasília
  const quinze = new Date(agora.getTime() + VALIDADE_PIX_MS);
  assertEquals(expiracao(agora, "2026-12-04 23:59:59"), quinze);
  assertEquals(expiracao(agora, "2026-12-04 12:05:00"), new Date("2026-12-04T15:05:00Z"));
  assertEquals(expiracao(agora, undefined), quinze);
  assertEquals(expiracao(agora, "lixo"), quinze);
});

Deno.test("cobranca: erros do banco SC400/SC409 viram 400/409; outros não", () => {
  assertEquals(erroDoBanco({ code: "SC409", message: "produto 7 indisponivel" })?.status, 409);
  assertEquals(erroDoBanco({ code: "SC409", message: "produto 7 indisponivel" })?.message, "produto 7 indisponivel");
  assertEquals(erroDoBanco({ code: "SC400", message: "itens vazios ou repetidos" })?.status, 400);
  assertEquals(erroDoBanco({ code: "23505", message: "duplicate" }), null);
});

Deno.test("cobranca: valor fora do limite do Asaas vira 409; o resto, 502", () => {
  // mensagem real do Asaas (03/12/2026) para R$ 2,50
  const minimo = { errors: [{ code: "invalid_object", description: "O valor da cobrança (R$ 2,50) menos o valor do desconto (R$ 0,00) não pode ser menor que R$ 5,00." }] };
  assertEquals(erroDoAsaas(400, minimo).status, 409);
  assertEquals(erroDoAsaas(400, minimo).message, "valor fora do limite do pix");
  assertEquals(erroDoAsaas(400, { errors: [{ description: "Cliente inválido" }] }).status, 502);
  assertEquals(erroDoAsaas(401, null).status, 502);
  assertEquals(erroDoAsaas(500, "erro").status, 502);
});

Deno.test("erro: campos extras vão junto (ex.: status no 409 de venda paga)", async () => {
  assertEquals(await erro(409, "venda ja paga", { status: "pago" }).json(), { erro: "venda ja paga", status: "pago" });
});

Deno.test("cobranca: total com os preços do banco (produto desconhecido conta 0)", () => {
  const precos = new Map([[7, 250], [1, 549]]);
  assertEquals(totalDaCompra([{ produto: 7, qtd: 2 }, { produto: 1, qtd: 1 }], precos), 1049);
  assertEquals(totalDaCompra([{ produto: 7, qtd: 1 }], precos), 250);
  assertEquals(totalDaCompra([{ produto: 99, qtd: 3 }], precos), 0);
});
