import { describe, expect, it } from 'vitest';
import { carrinhoOnline, nivelEstoque, precoAbaixoDoMinimo } from './regras';

describe('carrinho online', () => {
  const agora = new Date('2026-12-03T12:00:00Z');
  it('online até 10 min sem contato', () => {
    expect(carrinhoOnline('2026-12-03T11:55:00Z', agora)).toBe(true);
    expect(carrinhoOnline('2026-12-03T11:50:01Z', agora)).toBe(true);
  });
  it('offline com 10 min ou mais, ou sem contato nunca', () => {
    expect(carrinhoOnline('2026-12-03T11:50:00Z', agora)).toBe(false);
    expect(carrinhoOnline('2026-12-02T12:00:00Z', agora)).toBe(false);
    expect(carrinhoOnline(null, agora)).toBe(false);
  });
});

describe('estoque', () => {
  it('destaca baixo (<= 5) e negativo', () => {
    expect(nivelEstoque(6)).toBe('ok');
    expect(nivelEstoque(5)).toBe('baixo');
    expect(nivelEstoque(0)).toBe('baixo');
    expect(nivelEstoque(-1)).toBe('negativo');
  });
});

describe('preço mínimo (R$ 5,00, mínimo do PIX no Asaas)', () => {
  it('recusa produto à venda abaixo de R$ 5,00', () => {
    expect(precoAbaixoDoMinimo(499, true)).toBe(true);
    expect(precoAbaixoDoMinimo(0, true)).toBe(true);
  });
  it('aceita R$ 5,00 em diante', () => {
    expect(precoAbaixoDoMinimo(500, true)).toBe(false);
    expect(precoAbaixoDoMinimo(2790, true)).toBe(false);
  });
  it('não vale para produto fora de venda', () => {
    expect(precoAbaixoDoMinimo(100, false)).toBe(false);
  });
});
