// Regras de exibição do admin (funções puras, testadas em regras.spec.ts).
import { StatusVenda } from './tipos';

/** Carrinho manda status a cada 5 min: sem contato há 10 min ou mais = offline. */
export const ONLINE_MS = 10 * 60 * 1000;
/** Produto à venda custa no mínimo R$ 5,00: o Asaas não aceita PIX abaixo disso (compra de 1 item precisa poder ser paga). */
export const PRECO_MINIMO = 500;

/** Só vale para produto à venda: um produto desligado pode ficar com qualquer preço. */
export function precoAbaixoDoMinimo(centavos: number, ativo: boolean): boolean {
  return ativo && centavos < PRECO_MINIMO;
}

/** Estoque igual ou abaixo disto aparece destacado em Produtos. */
export const ESTOQUE_BAIXO = 5;

export function carrinhoOnline(ultimoContato: string | null, agora: Date = new Date()): boolean {
  if (!ultimoContato) return false;
  return agora.getTime() - new Date(ultimoContato).getTime() < ONLINE_MS;
}

export type NivelEstoque = 'ok' | 'baixo' | 'negativo';

export function nivelEstoque(estoque: number): NivelEstoque {
  if (estoque < 0) return 'negativo';
  if (estoque <= ESTOQUE_BAIXO) return 'baixo';
  return 'ok';
}

/** Texto e classe do selo (styles.css: .selo.ok / .aviso / .erro) de cada status de venda. */
export const STATUS_VENDA: Record<StatusVenda, { rotulo: string; classe: string }> = {
  pago: { rotulo: 'Pago', classe: 'ok' },
  aguardando: { rotulo: 'Aguardando', classe: 'aviso' },
  cancelado: { rotulo: 'Cancelado', classe: '' },
  expirado: { rotulo: 'Expirado', classe: '' },
};
