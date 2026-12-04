// Regras de exibição do admin (funções puras, testadas em regras.spec.ts).
import { StatusVenda } from './tipos';

/** Carrinho manda status a cada 5 min: sem contato há 10 min ou mais = offline. */
export const ONLINE_MS = 10 * 60 * 1000;
/** Estoque igual ou abaixo disto aparece destacado em Produtos. */
export const ESTOQUE_BAIXO = 5;
/** Preço mínimo de produto (centavos): o Asaas recusa PIX abaixo de R$ 5,00. O banco tem a mesma regra. */
export const PRECO_MINIMO = 500;

/** Erro do campo de preço: null (ok), "formato" (não é um valor) ou "minimo" (abaixo de R$ 5,00). */
export function erroDoPreco(centavos: number | null): 'formato' | 'minimo' | null {
  if (centavos === null) return 'formato';
  return centavos < PRECO_MINIMO ? 'minimo' : null;
}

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
  expirado: { rotulo: 'Expirado', classe: 'erro' },
};
