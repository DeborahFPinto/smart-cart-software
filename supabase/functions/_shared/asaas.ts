// Como entender o que o Asaas diz sobre uma cobrança (pagamento consultado ou evento do webhook). Sem acesso à rede.
// A conta do Asaas é compartilhada com outros sistemas: eventos de cobranças que não são do SmartCart são ignorados
// (a função procura a venda pelo id da cobrança; se não achar, não faz nada).

export type Situacao = "pago" | "expirado" | "cancelado";

/** Situação final de uma cobrança consultada em GET /payments/{id}; null = ainda pendente (ou nada a fazer). */
export function situacaoDoPagamento(p: { status?: unknown; deleted?: unknown }): Situacao | null {
  if (p.deleted === true) return "cancelado";
  switch (p.status) {
    case "RECEIVED":
    case "CONFIRMED":
    case "RECEIVED_IN_CASH":
      return "pago";
    case "OVERDUE":
      return "expirado";
    default:
      return null;
  }
}

export interface EventoAsaas {
  evento: string;
  pagamentoId: string;
  referencia: string | null; // externalReference = id da venda
  situacao: Situacao | null; // o que fazer com a venda; null = ignorar
}

/** Lê o corpo do webhook. null = não é evento de cobrança (responder 200 e ignorar). */
export function lerEvento(corpo: unknown): EventoAsaas | null {
  if (typeof corpo !== "object" || corpo === null) return null;
  const c = corpo as Record<string, unknown>;
  const p = c.payment as Record<string, unknown> | undefined;
  if (typeof c.event !== "string" || typeof p !== "object" || p === null || typeof p.id !== "string") return null;
  const situacoes: Record<string, Situacao> = {
    PAYMENT_RECEIVED: "pago",
    PAYMENT_CONFIRMED: "pago",
    PAYMENT_OVERDUE: "expirado",
    PAYMENT_DELETED: "cancelado",
  };
  return {
    evento: c.event,
    pagamentoId: p.id,
    referencia: typeof p.externalReference === "string" ? p.externalReference : null,
    situacao: situacoes[c.event] ?? null,
  };
}

/**
 * Mudança de status da venda permitida para cada situação:
 *  - pago: de qualquer status que não seja pago (dinheiro recebido é venda paga, mesmo cancelada ou expirada);
 *  - expirado / cancelado: só se ainda está aguardando.
 * Devolve os status de origem aceitos (para o UPDATE ... WHERE status IN (...)), o que torna tudo idempotente.
 */
export function origensPermitidas(s: Situacao): string[] {
  return s === "pago" ? ["aguardando", "cancelado", "expirado"] : ["aguardando"];
}
