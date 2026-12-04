import { ChangeDetectionStrategy, Component, computed, input } from '@angular/core';
import { reais } from './formato';

const MILHAR = new Intl.NumberFormat('pt-BR', { maximumFractionDigits: 0 });

/**
 * Preço no estilo de cartaz de supermercado (a assinatura visual do admin): "R$" pequeno, reais grandes em Anton e
 * centavos elevados. Para leitores de tela vale o texto normal ("R$ 119,11").
 */
@Component({
  selector: 'app-preco',
  changeDetection: ChangeDetectionStrategy.OnPush,
  host: {
    role: 'text',
    '[attr.aria-label]': 'texto()',
    '[class]': "'preco preco-' + tamanho()",
  },
  template: `<span class="rs" aria-hidden="true">R$</span><span class="inteiro" aria-hidden="true">{{
      partes().inteiro
    }}</span><span class="centavos" aria-hidden="true">,{{ partes().centavos }}</span>`,
  styles: `
    :host {
      display: inline-flex;
      align-items: flex-start;
      font-family: var(--sc-cartaz);
      font-weight: 400;
      line-height: 1;
      color: var(--sc-cor-preco, var(--sc-vinho));
      font-variant-numeric: tabular-nums;
      white-space: nowrap;
    }
    .rs {
      font-size: max(0.5em, 0.75rem); /* legível também no preço pequeno */
      margin: 0.1em 0.12em 0 0;
      letter-spacing: 0.02em;
    }
    .centavos {
      font-size: 0.55em;
      margin-top: 0.06em;
      letter-spacing: 0.01em;
    }
    :host(.preco-p) {
      font-size: 1.5rem;
    }
    :host(.preco-m) {
      font-size: 2rem;
    }
    :host(.preco-g) {
      font-size: clamp(3.5rem, 15vw, 5rem);
    }
  `,
})
export class Preco {
  /** Valor em centavos. */
  readonly centavos = input.required<number>();
  readonly tamanho = input<'p' | 'm' | 'g'>('p');

  protected readonly texto = computed(() => reais(this.centavos()));
  protected readonly partes = computed(() => {
    const c = Math.round(Number(this.centavos()) || 0);
    const negativo = c < 0 ? '−' : '';
    const abs = Math.abs(c);
    return {
      inteiro: negativo + MILHAR.format(Math.floor(abs / 100)),
      centavos: String(abs % 100).padStart(2, '0'),
    };
  });
}
