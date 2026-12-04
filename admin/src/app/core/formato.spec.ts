import { describe, expect, it } from 'vitest';
import {
  campoParaCentavos,
  centavosParaCampo,
  diaCurto,
  diaSaoPaulo,
  epcLegivel,
  haQuantoTempo,
  normalizarBusca,
  normalizarEpc,
  reais,
  somarDias,
} from './formato';

describe('dinheiro', () => {
  it('formata centavos em reais', () => {
    expect(reais(549)).toBe('R$ 5,49');
    expect(reais(123456)).toBe('R$ 1.234,56');
    expect(reais(0)).toBe('R$ 0,00');
    expect(reais(null)).toBe('—');
  });

  it('preenche o campo de preço', () => {
    expect(centavosParaCampo(549)).toBe('5,49');
    expect(centavosParaCampo(5)).toBe('0,05');
    expect(centavosParaCampo(100000)).toBe('1000,00');
  });

  it('lê o preço digitado', () => {
    expect(campoParaCentavos('5,49')).toBe(549);
    expect(campoParaCentavos('5.49')).toBe(549);
    expect(campoParaCentavos('5')).toBe(500);
    expect(campoParaCentavos('5,5')).toBe(550);
    expect(campoParaCentavos('0,05')).toBe(5);
    expect(campoParaCentavos('R$ 1.234,56')).toBe(123456);
    expect(campoParaCentavos('1234,56')).toBe(123456);
    expect(campoParaCentavos('1234.5')).toBe(123450);
    expect(campoParaCentavos(' 18,90 ')).toBe(1890);
    expect(campoParaCentavos('5,')).toBe(500);
  });

  it('recusa preço inválido', () => {
    for (const t of ['', 'abc', '-1', '5,499', '1.23.4', '1,2,3', '12.34,5.6', '1e3', '999999999']) {
      expect(campoParaCentavos(t), t).toBeNull();
    }
  });

  it('ida e volta sem perder centavos', () => {
    for (const c of [0, 1, 10, 99, 549, 1890, 2790, 123456]) {
      expect(campoParaCentavos(centavosParaCampo(c))).toBe(c);
    }
  });
});

describe('texto', () => {
  it('busca ignora acento e maiúsculas', () => {
    expect(normalizarBusca('  Café Torrado ')).toBe('cafe torrado');
    expect(normalizarBusca('FEIJÃO')).toBe('feijao');
  });

  it('EPC: aceita espaços e minúsculas, exige 24 hexadecimais', () => {
    expect(normalizarEpc('e200 4717 d9b0 6426 e182 0113')).toBe('E2004717D9B06426E1820113');
    expect(normalizarEpc('E2:00:47:17:D9:B0:64:26:E1:82:01:13')).toBe('E2004717D9B06426E1820113');
    expect(normalizarEpc('E2004717D9B06426E182011')).toBeNull();
    expect(normalizarEpc('E2004717D9B06426E182011G')).toBeNull();
    expect(epcLegivel('E2004717D9B06426E1820113')).toBe('E200 4717 D9B0 6426 E182 0113');
  });
});

describe('datas', () => {
  it('dia no fuso de São Paulo', () => {
    // 02:30 UTC de 04/12 ainda é 03/12 em São Paulo (UTC-3)
    expect(diaSaoPaulo(new Date('2026-12-04T02:30:00Z'))).toBe('2026-12-03');
    expect(diaSaoPaulo(new Date('2026-12-04T03:30:00Z'))).toBe('2026-12-04');
  });

  it('soma dias atravessando mês e ano', () => {
    expect(somarDias('2026-12-30', 3)).toBe('2027-01-02');
    expect(somarDias('2026-03-01', -1)).toBe('2026-02-28');
    expect(diaCurto('2026-12-03')).toBe('03/12');
  });

  it('há quanto tempo', () => {
    const agora = new Date('2026-12-03T12:00:00Z');
    expect(haQuantoTempo(new Date('2026-12-03T11:59:30Z'), agora)).toBe('agora');
    expect(haQuantoTempo(new Date('2026-12-03T11:57:00Z'), agora)).toBe('há 3 min');
    expect(haQuantoTempo(new Date('2026-12-03T09:00:00Z'), agora)).toBe('há 3 h');
    expect(haQuantoTempo(new Date('2026-11-28T12:00:00Z'), agora)).toBe('há 5 dias');
  });
});
