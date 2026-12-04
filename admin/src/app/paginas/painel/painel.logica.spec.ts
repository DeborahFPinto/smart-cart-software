import { describe, expect, it } from 'vitest';
import { resumir, serieDiaria, VendasDoDia } from './painel.logica';

const d = (dia: string, vendas: number, faturamento: number): VendasDoDia => ({
  dia,
  vendas,
  faturamento,
  ticket_medio: vendas ? Math.round(faturamento / vendas) : 0,
});

describe('série diária', () => {
  it('14 dias até hoje, com zero onde não houve venda', () => {
    const s = serieDiaria([d('2026-12-03', 2, 1000), d('2026-11-25', 1, 500)], '2026-12-03');
    expect(s).toHaveLength(14);
    expect(s[0].dia).toBe('2026-11-20');
    expect(s[13]).toEqual(d('2026-12-03', 2, 1000));
    expect(s.find((x) => x.dia === '2026-11-25')?.faturamento).toBe(500);
    expect(s.filter((x) => x.faturamento === 0)).toHaveLength(12);
  });

  it('ignora dias fora da janela', () => {
    const s = serieDiaria([d('2026-11-01', 9, 9999)], '2026-12-03');
    expect(s.every((x) => x.faturamento === 0)).toBe(true);
  });
});

describe('resumo', () => {
  const linhas = [
    d('2026-12-03', 2, 1000), // hoje
    d('2026-11-30', 1, 2000),
    d('2026-11-27', 1, 300), // 1º dia da janela de 7
    d('2026-11-26', 5, 9999), // fora dos 7 dias
  ];

  it('hoje e últimos 7 dias (hoje incluído)', () => {
    expect(resumir(linhas, '2026-12-03')).toEqual({
      hojeFaturamento: 1000,
      hojeVendas: 2,
      semanaFaturamento: 3300,
      semanaVendas: 4,
      semanaTicket: 825,
    });
  });

  it('sem vendas: tudo zero, sem dividir por zero', () => {
    expect(resumir([], '2026-12-03')).toEqual({
      hojeFaturamento: 0,
      hojeVendas: 0,
      semanaFaturamento: 0,
      semanaVendas: 0,
      semanaTicket: 0,
    });
  });
});
