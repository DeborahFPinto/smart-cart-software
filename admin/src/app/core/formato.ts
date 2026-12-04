// Funções puras de formatação e validação (testadas em formato.spec.ts).
// Dinheiro no banco é sempre em CENTAVOS (inteiro); na tela, em reais.

const BRL = new Intl.NumberFormat('pt-BR', { style: 'currency', currency: 'BRL' });

/** 549 -> "R$ 5,49". */
export function reais(centavos: number | null | undefined): string {
  if (centavos === null || centavos === undefined) return '—';
  return BRL.format(centavos / 100).replace(/ /g, ' ');
}

/** 549 -> "5,49" (valor para preencher um campo de preço). */
export function centavosParaCampo(centavos: number): string {
  const sinal = centavos < 0 ? '-' : '';
  const c = Math.abs(Math.trunc(centavos));
  return `${sinal}${Math.floor(c / 100)},${String(c % 100).padStart(2, '0')}`;
}

/**
 * Preço digitado em reais -> centavos; null se não for um valor válido (>= 0, até 2 casas).
 * Aceita "5,49", "5.49", "5", "R$ 1.234,56", "1234.5".
 */
export function campoParaCentavos(texto: string): number | null {
  let s = texto.replace(/R\$/i, '').replace(/\s/g, '');
  if (s === '') return null;
  if (s.includes(',')) {
    // formato brasileiro: ponto é separador de milhar
    if (!/^\d{1,3}(\.\d{3})*(,\d{0,2})?$|^\d+(,\d{0,2})?$/.test(s)) return null;
    s = s.replace(/\./g, '').replace(',', '.');
  } else if (!/^\d+(\.\d{0,2})?$/.test(s)) {
    return null;
  }
  const [inteiro, fracao = ''] = s.split('.');
  const centavos = Number(inteiro) * 100 + Number(fracao.padEnd(2, '0') || '0');
  return Number.isSafeInteger(centavos) && centavos <= 99_999_999 ? centavos : null;
}

/** Para buscas: minúsculas e sem acento ("Café" -> "cafe"). */
export function normalizarBusca(s: string): string {
  return s
    .normalize('NFD')
    .replace(/[̀-ͯ]/g, '')
    .toLowerCase()
    .trim();
}

/** EPC digitado -> 24 caracteres hexadecimais maiúsculos (ignora espaços e ":"/"-"); null se inválido. */
export function normalizarEpc(texto: string): string | null {
  const s = texto.replace(/[\s:-]/g, '').toUpperCase();
  return /^[0-9A-F]{24}$/.test(s) ? s : null;
}

/** "E2004717D9B06426E1820113" -> "E200 4717 D9B0 6426 E182 0113" (mais fácil de conferir com a etiqueta). */
export function epcLegivel(epc: string): string {
  return epc.replace(/(.{4})(?=.)/g, '$1 ');
}

/** Data (dia) no fuso de São Paulo, como o banco usa nas views: "2026-12-03". */
export function diaSaoPaulo(d: Date): string {
  return new Intl.DateTimeFormat('en-CA', {
    timeZone: 'America/Sao_Paulo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(d);
}

/** Soma n dias a um dia "AAAA-MM-DD" (sem depender do fuso do navegador). */
export function somarDias(dia: string, n: number): string {
  const [a, m, d] = dia.split('-').map(Number);
  const t = new Date(Date.UTC(a, m - 1, d + n));
  return t.toISOString().slice(0, 10);
}

/** "2026-12-03" -> "03/12". */
export function diaCurto(dia: string): string {
  const [, m, d] = dia.split('-');
  return `${d}/${m}`;
}

/** Há quanto tempo: "agora", "há 3 min", "há 2 h", "há 5 dias". */
export function haQuantoTempo(desde: Date, agora: Date = new Date()): string {
  const s = Math.max(0, Math.round((agora.getTime() - desde.getTime()) / 1000));
  if (s < 60) return 'agora';
  const min = Math.floor(s / 60);
  if (min < 60) return `há ${min} min`;
  const h = Math.floor(min / 60);
  if (h < 48) return `há ${h} h`;
  return `há ${Math.floor(h / 24)} dias`;
}
