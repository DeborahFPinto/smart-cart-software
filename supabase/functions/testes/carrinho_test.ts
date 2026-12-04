// Testes da lógica da função carrinho (sem rede).  Rodar:  npx deno test supabase/functions/testes/
import { assertEquals, assertRejects, assertThrows } from "jsr:@std/assert@1";
import {
  caminhoDaRota,
  erro,
  ErroApi,
  escolherRota,
  hashToken,
  LIMITE_CORPO,
  LIMITE_EPCS,
  lerJson,
  lerStatus,
  lerToken,
  lerVersao,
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

Deno.test("rota: 404 para caminho desconhecido, 405 para método errado", () => {
  assertEquals(escolherRota("GET", "/catalogo"), "catalogo");
  assertEquals(escolherRota("POST", "/status"), "status");
  assertEquals(status(() => escolherRota("GET", "/")), 404);
  assertEquals(status(() => escolherRota("GET", "/cobranca")), 404);
  assertEquals(status(() => escolherRota("POST", "/catalogo")), 405);
  assertEquals(status(() => escolherRota("GET", "/status")), 405);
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
