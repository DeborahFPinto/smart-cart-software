// Testes da interpretação das respostas e eventos do Asaas (sem rede).  Rodar:  npx deno test supabase/functions/testes/
import { assertEquals } from "jsr:@std/assert@1";
import { lerEvento, origensPermitidas, situacaoDoPagamento } from "../_shared/asaas.ts";
import { iguaisSemPressa } from "../_shared/http.ts";

Deno.test("pagamento consultado: recebido/confirmado = pago; vencido = expirado; removido = cancelado", () => {
  assertEquals(situacaoDoPagamento({ status: "RECEIVED" }), "pago");
  assertEquals(situacaoDoPagamento({ status: "CONFIRMED" }), "pago");
  assertEquals(situacaoDoPagamento({ status: "RECEIVED_IN_CASH" }), "pago");
  assertEquals(situacaoDoPagamento({ status: "OVERDUE" }), "expirado");
  assertEquals(situacaoDoPagamento({ status: "PENDING", deleted: true }), "cancelado");
  assertEquals(situacaoDoPagamento({ status: "PENDING" }), null);
  assertEquals(situacaoDoPagamento({ status: "REFUNDED" }), null);
  assertEquals(situacaoDoPagamento({}), null);
});

Deno.test("evento: eventos de cobrança viram a situação da venda", () => {
  const ev = (event: string) => lerEvento({ id: "evt_1", event, payment: { id: "pay_1", externalReference: "abc" } });
  assertEquals(ev("PAYMENT_RECEIVED"), { evento: "PAYMENT_RECEIVED", pagamentoId: "pay_1", referencia: "abc", situacao: "pago" });
  assertEquals(ev("PAYMENT_CONFIRMED")?.situacao, "pago");
  assertEquals(ev("PAYMENT_OVERDUE")?.situacao, "expirado");
  assertEquals(ev("PAYMENT_DELETED")?.situacao, "cancelado");
  assertEquals(ev("PAYMENT_CREATED")?.situacao, null); // válido, mas ignorado
});

Deno.test("evento: corpo sem cobrança é ignorado", () => {
  for (const corpo of [null, "x", {}, { event: "PAYMENT_RECEIVED" }, { event: "PAYMENT_RECEIVED", payment: {} },
    { event: 3, payment: { id: "pay_1" } }, { event: "TRANSFER_DONE", transfer: { id: "t" } }]) {
    assertEquals(lerEvento(corpo), null, JSON.stringify(corpo));
  }
  assertEquals(lerEvento({ event: "PAYMENT_RECEIVED", payment: { id: "pay_1" } })?.referencia, null);
});

Deno.test("transições: pago vale de qualquer status não pago; expirar/cancelar só de aguardando", () => {
  assertEquals(origensPermitidas("pago"), ["aguardando", "cancelado", "expirado"]);
  assertEquals(origensPermitidas("expirado"), ["aguardando"]);
  assertEquals(origensPermitidas("cancelado"), ["aguardando"]);
});

Deno.test("token do webhook: comparação exata", () => {
  const t = "a".repeat(40);
  assertEquals(iguaisSemPressa(t, t), true);
  assertEquals(iguaisSemPressa(t, t + "a"), false);
  assertEquals(iguaisSemPressa(t, "b" + t.slice(1)), false);
  assertEquals(iguaisSemPressa("", t), false);
});
