// Contas do painel (funções puras, testadas em painel.logica.spec.ts).
// Os dados vêm das views vendas_por_dia e produtos_mais_vendidos: só vendas PAGAS, dia no fuso de São Paulo.
import { somarDias } from '../../core/formato';

export interface VendasDoDia {
  dia: string; // "AAAA-MM-DD"
  vendas: number;
  faturamento: number; // centavos
  ticket_medio: number; // centavos
}

export interface ProdutoVendido {
  produto_id: number;
  nome: string;
  unidades: number;
  faturamento: number; // centavos
}

export interface Resumo {
  hojeFaturamento: number;
  hojeVendas: number;
  semanaFaturamento: number;
  semanaVendas: number;
  semanaTicket: number; // centavos; 0 se não houve venda
}

/** Os últimos `dias` dias até `hoje` (inclusive), em ordem, com zero nos dias sem venda. */
export function serieDiaria(linhas: VendasDoDia[], hoje: string, dias = 14): VendasDoDia[] {
  const porDia = new Map(linhas.map((l) => [l.dia, l]));
  const serie: VendasDoDia[] = [];
  for (let i = dias - 1; i >= 0; i--) {
    const dia = somarDias(hoje, -i);
    serie.push(porDia.get(dia) ?? { dia, vendas: 0, faturamento: 0, ticket_medio: 0 });
  }
  return serie;
}

/** Cartões do topo: hoje e os últimos 7 dias (hoje incluído). */
export function resumir(linhas: VendasDoDia[], hoje: string): Resumo {
  const inicioSemana = somarDias(hoje, -6);
  let semanaFaturamento = 0;
  let semanaVendas = 0;
  for (const l of linhas) {
    if (l.dia >= inicioSemana && l.dia <= hoje) {
      semanaFaturamento += Number(l.faturamento);
      semanaVendas += Number(l.vendas);
    }
  }
  const h = linhas.find((l) => l.dia === hoje);
  return {
    hojeFaturamento: h ? Number(h.faturamento) : 0,
    hojeVendas: h ? Number(h.vendas) : 0,
    semanaFaturamento,
    semanaVendas,
    semanaTicket: semanaVendas ? Math.round(semanaFaturamento / semanaVendas) : 0,
  };
}
