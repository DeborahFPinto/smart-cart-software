import { describe, expect, it } from 'vitest';
import { carrinhoOnline, erroDoPreco, nivelEstoque } from './regras';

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

describe('preço mínimo', () => {
  it('R$ 5,00 ou mais passa; abaixo ou inválido não', () => {
    expect(erroDoPreco(500)).toBe(null);
    expect(erroDoPreco(549)).toBe(null);
    expect(erroDoPreco(499)).toBe('minimo');
    expect(erroDoPreco(0)).toBe('minimo');
    expect(erroDoPreco(null)).toBe('formato');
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
