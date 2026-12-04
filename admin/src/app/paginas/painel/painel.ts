import { ChangeDetectionStrategy, Component, computed, inject, OnInit, signal } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MatIconModule } from '@angular/material/icon';
import { MatTooltipModule } from '@angular/material/tooltip';
import { RouterLink } from '@angular/router';
import {
  BarController,
  BarElement,
  CategoryScale,
  ChartConfiguration,
  LinearScale,
  Tooltip,
} from 'chart.js';
import { BaseChartDirective, provideCharts } from 'ng2-charts';
import { mensagemDeErro } from '../../core/erros';
import { diaCurto, diaSaoPaulo, reais } from '../../core/formato';
import { Preco } from '../../core/preco';
import { ProdutoVendido, resumir, serieDiaria, VendasDoDia } from './painel.logica';
import { PainelService } from './painel.service';

const VINHO = '#70020f';
const VINHO_CLARO = '#c98a92'; // dias anteriores: mesmo tom, mais claro (contraste ≥ 3:1 com o branco nas bordas)
const FIO = '#ead9da';
const TEXTO_2 = '#5b4446';

/** Painel de métricas (tela inicial): só vendas pagas, dias no fuso de São Paulo. */
@Component({
  selector: 'app-painel',
  imports: [BaseChartDirective, MatButtonModule, MatIconModule, MatTooltipModule, RouterLink, Preco],
  // Só as peças do Chart.js usadas aqui (barras), e só nesta página.
  providers: [
    provideCharts({ registerables: [BarController, BarElement, CategoryScale, LinearScale, Tooltip] }),
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Painel</h1>
        <button
          matIconButton
          (click)="carregar()"
          [disabled]="carregando()"
          matTooltip="Atualizar"
          aria-label="Atualizar o painel"
          [class.girando]="carregando() && carregou()"
        >
          <mat-icon>refresh</mat-icon>
        </button>
      </div>
      <p class="pagina-sub">Só vendas pagas · horário de Brasília · hoje, {{ hojeTexto() }}</p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <div class="topo-painel">
        <article class="cartaz" aria-labelledby="cartaz-titulo">
          <h2 id="cartaz-titulo">Faturamento de hoje</h2>
          <div class="cartaz-valor">
            @if (carregou()) {
              <app-preco [centavos]="resumo().hojeFaturamento" tamanho="g" />
            } @else {
              <span class="esqueleto valor-g"></span>
            }
          </div>
          <p class="cartaz-rodape">
            @if (carregou()) {
              {{ vendasTexto(resumo().hojeVendas) }}
            } @else {
              <span class="esqueleto" style="width: 9rem"></span>
            }
          </p>
        </article>

        <dl class="faixa" aria-label="Últimos 7 dias, hoje incluído">
          <div class="faixa-item">
            <dt>Últimos 7 dias</dt>
            <dd>
              @if (carregou()) {
                <app-preco [centavos]="resumo().semanaFaturamento" tamanho="m" />
              } @else {
                <span class="esqueleto valor-m"></span>
              }
            </dd>
          </div>
          <div class="faixa-item">
            <dt>Vendas em 7 dias</dt>
            <dd>
              @if (carregou()) {
                <span class="numero">{{ resumo().semanaVendas }}</span>
              } @else {
                <span class="esqueleto valor-m" style="width: 2.5rem"></span>
              }
            </dd>
          </div>
          <div class="faixa-item">
            <dt>Ticket médio</dt>
            <dd>
              @if (!carregou()) {
                <span class="esqueleto valor-m"></span>
              } @else if (resumo().semanaVendas) {
                <app-preco [centavos]="resumo().semanaTicket" tamanho="m" />
              } @else {
                <span class="numero">—</span>
              }
            </dd>
          </div>
        </dl>
      </div>

      <div class="blocos">
        <article class="bloco">
          <h2>Faturamento por dia</h2>
          <p class="sutil">Últimos 14 dias · hoje em destaque</p>
          <div class="tela-grafico">
            <canvas
              baseChart
              type="bar"
              [data]="dadosGrafico()"
              [options]="opcoesGrafico"
              role="img"
              [attr.aria-label]="descricaoGrafico()"
            ></canvas>
            @if (carregou() && semVendas14()) {
              <p class="grafico-vazio">Nenhuma venda paga nos últimos 14 dias.</p>
            }
          </div>
        </article>

        <article class="bloco">
          <div class="bloco-topo">
            <h2>Mais vendidos</h2>
            <a matButton routerLink="/vendas">Ver vendas</a>
          </div>
          @if (!carregou()) {
            <ol class="ranking" aria-hidden="true">
              @for (i of [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]; track i) {
                <li>
                  <span class="pos">{{ i }}</span>
                  <div class="info">
                    <span class="esqueleto" style="width: 70%"></span>
                    <span class="trilho"></span>
                    <span class="esqueleto" style="width: 30%; height: 10px"></span>
                  </div>
                </li>
              }
            </ol>
          } @else if (maisVendidos().length === 0) {
            <p class="vazio">
              <strong>Nenhuma venda paga ainda</strong>
              Quando o carrinho vender, os produtos aparecem aqui.
            </p>
          } @else {
            <ol class="ranking">
              @for (p of maisVendidos(); track p.produto_id; let i = $index) {
                <li>
                  <span class="pos">{{ i + 1 }}</span>
                  <div class="info">
                    <div class="linha">
                      <span class="nome">{{ p.nome }}</span>
                      <span class="unidades">{{ p.unidades }} un.</span>
                    </div>
                    <span class="trilho" aria-hidden="true">
                      <span class="preenchido" [style.width.%]="(p.unidades / maxUnidades()) * 100"></span>
                    </span>
                    <span class="sutil">{{ reais(p.faturamento) }}</span>
                  </div>
                </li>
              }
            </ol>
          }
        </article>
      </div>
    </section>
  `,
  styles: `
    .girando mat-icon {
      animation: girar 0.9s linear infinite;
    }
    @keyframes girar {
      to {
        transform: rotate(360deg);
      }
    }

    /* Cartaz do dia + faixa da semana */
    .topo-painel {
      display: grid;
      grid-template-columns: minmax(0, 1.25fr) minmax(0, 1fr);
      gap: 16px;
      margin-bottom: 16px;
    }
    .cartaz {
      display: flex;
      flex-direction: column;
      justify-content: space-between;
      padding: 20px 24px;
      border-radius: 20px;
      background: var(--sc-rosa);
      color: var(--sc-vinho);
    }
    .cartaz h2 {
      margin: 0;
      font: var(--mat-sys-title-medium);
      font-weight: 600;
    }
    .cartaz-valor {
      display: flex;
      align-items: center;
      height: 5.5rem; /* altura fixa: o valor entra sem empurrar nada */
      margin: 8px 0 4px;
    }
    .cartaz-rodape {
      margin: 0;
      min-height: 1.25rem;
      font: var(--mat-sys-body-large);
      color: #6d2a31;
    }
    .valor-g {
      width: 12rem;
      height: 4rem;
      border-radius: 12px;
      background-color: #f6c7cc;
    }
    .cartaz .esqueleto {
      background: linear-gradient(90deg, #f6c7cc 0%, #fbd6da 50%, #f6c7cc 100%);
      background-size: 200% 100%;
    }

    .faixa {
      display: grid;
      grid-template-columns: 1fr;
      margin: 0;
      border-radius: 20px;
      border: 1px solid var(--sc-fio);
      background: var(--mat-sys-surface);
    }
    .faixa-item {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 12px;
      padding: 14px 20px;
    }
    .faixa-item + .faixa-item {
      border-top: 1px solid var(--sc-fio);
    }
    dt {
      font: var(--mat-sys-body-large);
      color: var(--sc-texto-2);
    }
    dd {
      display: flex;
      align-items: center;
      height: 2.25rem;
      margin: 0;
    }
    .numero {
      font-family: var(--sc-cartaz);
      font-size: 2rem;
      line-height: 1;
      color: var(--sc-vinho);
      font-variant-numeric: tabular-nums;
    }
    .valor-m {
      width: 6rem;
      height: 1.75rem;
      border-radius: 8px;
    }

    /* Gráfico + ranking */
    .blocos {
      display: grid;
      grid-template-columns: minmax(0, 1.6fr) minmax(280px, 1fr);
      gap: 16px;
    }
    .bloco {
      padding: 20px 20px 16px;
      border-radius: 20px;
      border: 1px solid var(--sc-fio);
      background: var(--mat-sys-surface);
    }
    .bloco h2 {
      margin: 0;
      font: var(--mat-sys-title-large);
      font-weight: 600;
      color: var(--mat-sys-on-surface);
    }
    .bloco > .sutil {
      margin: 2px 0 0;
    }
    .bloco-topo {
      display: flex;
      align-items: center;
      justify-content: space-between;
      margin: -6px -8px 4px 0;
    }
    .tela-grafico {
      position: relative;
      height: 260px;
      margin-top: 12px;
    }
    .grafico-vazio {
      position: absolute;
      inset: 0;
      display: grid;
      place-items: center;
      margin: 0;
      color: var(--sc-texto-2);
    }

    .ranking {
      list-style: none;
      margin: 8px 0 0;
      padding: 0;
      display: flex;
      flex-direction: column;
      gap: 14px;
    }
    .ranking li {
      display: flex;
      gap: 12px;
      align-items: flex-start;
    }
    .pos {
      flex: none;
      width: 1.5rem;
      font-family: var(--sc-cartaz);
      font-size: 1.375rem;
      line-height: 1.1;
      text-align: center;
      color: var(--sc-vinho);
    }
    .info {
      flex: 1;
      min-width: 0;
      display: flex;
      flex-direction: column;
      gap: 4px;
    }
    .linha {
      display: flex;
      justify-content: space-between;
      gap: 8px;
      font: var(--mat-sys-body-large);
    }
    .nome {
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .unidades {
      flex: none;
      font-weight: 600;
      font-variant-numeric: tabular-nums;
    }
    .trilho {
      display: block;
      height: 6px;
      border-radius: 3px;
      background: var(--sc-rosa);
      overflow: hidden;
    }
    .preenchido {
      display: block;
      height: 100%;
      border-radius: 3px;
      background: var(--sc-vinho);
    }

    /* Computador: o gráfico cresce até a altura do ranking (sem buraco embaixo dele) */
    @media (min-width: 1000px) {
      .blocos > .bloco:first-child {
        display: flex;
        flex-direction: column;
      }
      .tela-grafico {
        flex: 1;
        height: auto;
        min-height: 260px;
      }
    }
    @media (max-width: 999px) {
      .blocos {
        grid-template-columns: minmax(0, 1fr);
      }
    }
    @media (max-width: 839px) {
      .topo-painel {
        grid-template-columns: minmax(0, 1fr);
        gap: 12px;
      }
      .cartaz {
        padding: 16px 20px;
      }
      .cartaz-valor {
        height: 4.75rem;
      }
      /* No celular a semana vira uma faixa de 3 colunas separadas por fios */
      .faixa {
        grid-template-columns: repeat(3, minmax(0, 1fr));
      }
      .faixa-item {
        flex-direction: column;
        align-items: flex-start;
        justify-content: space-between;
        gap: 6px;
        padding: 12px 12px 14px;
      }
      .faixa-item + .faixa-item {
        border-top: 0;
        border-left: 1px solid var(--sc-fio);
      }
      dt {
        font: var(--mat-sys-body-small);
        line-height: 1.25;
        min-height: 2.5em;
      }
      .numero,
      .faixa app-preco {
        font-size: 1.625rem;
      }
      .bloco {
        padding: 16px 16px 12px;
      }
      .tela-grafico {
        height: 220px;
      }
    }
  `,
})
export class Painel implements OnInit {
  private readonly servico = inject(PainelService);

  protected readonly reais = reais;
  private readonly hoje = signal(diaSaoPaulo(new Date()));
  protected readonly hojeTexto = computed(() => diaCurto(this.hoje()));

  private readonly porDia = signal<VendasDoDia[]>([]);
  protected readonly maisVendidos = signal<ProdutoVendido[]>([]);
  protected readonly carregando = signal(true);
  /** Já carregou pelo menos uma vez: daí em diante "Atualizar" mantém os números na tela enquanto busca. */
  protected readonly carregou = signal(false);
  protected readonly erro = signal('');

  protected readonly resumo = computed(() => resumir(this.porDia(), this.hoje()));
  private readonly serie = computed(() => serieDiaria(this.porDia(), this.hoje()));
  protected readonly semVendas14 = computed(() => this.serie().every((d) => d.faturamento === 0));
  protected readonly maxUnidades = computed(() =>
    Math.max(1, ...this.maisVendidos().map((p) => p.unidades)),
  );
  protected readonly descricaoGrafico = computed(() => {
    const total = this.serie().reduce((s, d) => s + Number(d.faturamento), 0);
    return `Gráfico de barras do faturamento por dia nos últimos 14 dias; total de ${reais(total)}.`;
  });

  protected readonly dadosGrafico = computed<ChartConfiguration<'bar'>['data']>(() => {
    const serie = this.serie();
    const hoje = this.hoje();
    return {
      labels: serie.map((d) => diaCurto(d.dia)),
      datasets: [
        {
          label: 'Faturamento',
          data: serie.map((d) => Number(d.faturamento) / 100),
          backgroundColor: serie.map((d) => (d.dia === hoje ? VINHO : VINHO_CLARO)),
          hoverBackgroundColor: VINHO,
          borderRadius: 6,
          borderSkipped: 'start',
          maxBarThickness: 32,
        },
      ],
    };
  });

  protected readonly opcoesGrafico: ChartConfiguration<'bar'>['options'] = {
    responsive: true,
    maintainAspectRatio: false,
    animation: false,
    layout: { padding: { top: 4 } },
    scales: {
      x: {
        grid: { display: false },
        border: { color: FIO },
        ticks: { color: TEXTO_2, font: { family: 'Roboto', size: 11 }, maxRotation: 0, autoSkipPadding: 6 },
      },
      y: {
        beginAtZero: true,
        grid: { color: FIO },
        border: { display: false },
        ticks: {
          color: TEXTO_2,
          font: { family: 'Roboto', size: 11 },
          maxTicksLimit: 5,
          callback: (v) => 'R$ ' + Math.round(Number(v)),
        },
      },
    },
    plugins: {
      tooltip: {
        backgroundColor: '#2b0a0d',
        titleFont: { family: 'Roboto', weight: 600 },
        bodyFont: { family: 'Roboto' },
        padding: 10,
        cornerRadius: 8,
        displayColors: false,
        callbacks: {
          label: (ctx) => {
            const d = this.serie()[ctx.dataIndex];
            const n = Number(d.vendas);
            return `${reais(Number(d.faturamento))} · ${n} ${n === 1 ? 'venda' : 'vendas'}`;
          },
        },
      },
    },
  };

  ngOnInit(): void {
    void this.carregar();
  }

  protected vendasTexto(n: number): string {
    return n === 0 ? 'Nenhuma venda paga ainda hoje' : n === 1 ? '1 venda paga' : `${n} vendas pagas`;
  }

  protected async carregar(): Promise<void> {
    this.carregando.set(true);
    this.erro.set('');
    this.hoje.set(diaSaoPaulo(new Date()));
    try {
      const [porDia, maisVendidos] = await Promise.all([
        this.servico.vendasPorDia(this.hoje()),
        this.servico.maisVendidos(),
      ]);
      this.porDia.set(porDia);
      this.maisVendidos.set(maisVendidos);
      this.carregou.set(true);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.carregando.set(false);
    }
  }
}
