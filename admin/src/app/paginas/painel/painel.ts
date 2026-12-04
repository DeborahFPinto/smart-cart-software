import { ChangeDetectionStrategy, Component, computed, inject, OnInit, signal } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MatIconModule } from '@angular/material/icon';
import { MatProgressBarModule } from '@angular/material/progress-bar';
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
import { ProdutoVendido, resumir, serieDiaria, VendasDoDia } from './painel.logica';
import { PainelService } from './painel.service';

const VERDE = '#006e1c';
const VERDE_CLARO = 'rgba(0, 110, 28, 0.35)';

/** Painel de métricas: só vendas pagas, datas no fuso de São Paulo. Tela inicial depois do login. */
@Component({
  selector: 'app-painel',
  imports: [BaseChartDirective, MatButtonModule, MatIconModule, MatProgressBarModule, RouterLink],
  // Só as peças do Chart.js usadas aqui (barras), e só nesta página (o resto do app não carrega o Chart.js).
  providers: [
    provideCharts({ registerables: [BarController, BarElement, CategoryScale, LinearScale, Tooltip] }),
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Painel</h1>
        <button matButton (click)="carregar()" [disabled]="carregando()">
          <mat-icon>refresh</mat-icon> Atualizar
        </button>
      </div>
      <p class="pagina-sub">Só vendas pagas · dias no horário de Brasília · hoje é {{ hojeTexto() }}</p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }
      @if (carregando()) {
        <mat-progress-bar mode="indeterminate" class="barra" />
      }

      <div class="cartoes">
        <article class="cartao destaque">
          <h2>Faturamento hoje</h2>
          <p class="valor">{{ reais(resumo().hojeFaturamento) }}</p>
          <p class="sutil">{{ vendasTexto(resumo().hojeVendas) }}</p>
        </article>
        <article class="cartao">
          <h2>Últimos 7 dias</h2>
          <p class="valor">{{ reais(resumo().semanaFaturamento) }}</p>
          <p class="sutil">faturamento, hoje incluído</p>
        </article>
        <article class="cartao">
          <h2>Vendas em 7 dias</h2>
          <p class="valor">{{ resumo().semanaVendas }}</p>
          <p class="sutil">compras pagas</p>
        </article>
        <article class="cartao">
          <h2>Ticket médio</h2>
          <p class="valor">{{ resumo().semanaVendas ? reais(resumo().semanaTicket) : '—' }}</p>
          <p class="sutil">por compra, últimos 7 dias</p>
        </article>
      </div>

      <div class="blocos">
        <article class="bloco grafico">
          <h2>Faturamento por dia · últimos 14 dias</h2>
          <div class="tela-grafico">
            <canvas
              baseChart
              type="bar"
              [data]="dadosGrafico()"
              [options]="opcoesGrafico"
              aria-label="Gráfico de barras do faturamento por dia nos últimos 14 dias"
              role="img"
            ></canvas>
          </div>
          @if (!carregando() && semVendas14()) {
            <p class="sutil vazio">Nenhuma venda paga nos últimos 14 dias.</p>
          }
        </article>

        <article class="bloco">
          <h2>Mais vendidos</h2>
          @if (maisVendidos().length === 0) {
            <p class="sutil vazio">
              {{ carregando() ? 'Carregando…' : 'Nenhuma venda paga ainda.' }}
            </p>
          } @else {
            <ol class="ranking">
              @for (p of maisVendidos(); track p.produto_id; let i = $index) {
                <li>
                  <span class="pos">{{ i + 1 }}</span>
                  <div class="info">
                    <div class="linha">
                      <span class="nome">{{ p.nome }}</span>
                      <span class="num">{{ p.unidades }} un.</span>
                    </div>
                    <div class="trilho">
                      <div class="preenchido" [style.width.%]="(p.unidades / maxUnidades()) * 100"></div>
                    </div>
                    <span class="sutil">{{ reais(p.faturamento) }}</span>
                  </div>
                </li>
              }
            </ol>
          }
          <a matButton routerLink="/vendas" class="ver-vendas">Ver todas as vendas</a>
        </article>
      </div>
    </section>
  `,
  styles: `
    .barra {
      margin-bottom: 12px;
    }
    .cartoes {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
      gap: 16px;
      margin-bottom: 16px;
    }
    .cartao,
    .bloco {
      padding: 16px 20px;
      border-radius: 16px;
      border: 1px solid var(--mat-sys-outline-variant);
      background: var(--mat-sys-surface);
    }
    .cartao.destaque {
      background: var(--mat-sys-primary-container);
      border-color: transparent;
      color: var(--mat-sys-on-primary-container);
    }
    .cartao.destaque .sutil {
      color: inherit;
      opacity: 0.8;
    }
    h2 {
      font: var(--mat-sys-title-small);
      margin: 0 0 8px;
      color: var(--mat-sys-on-surface-variant);
    }
    .destaque h2 {
      color: inherit;
    }
    .valor {
      font: var(--mat-sys-headline-medium);
      font-weight: 500;
      font-variant-numeric: tabular-nums;
      margin: 0;
    }
    .cartao .sutil {
      margin: 4px 0 0;
    }
    .blocos {
      display: grid;
      grid-template-columns: minmax(0, 2fr) minmax(280px, 1fr);
      gap: 16px;
    }
    @media (max-width: 899px) {
      .blocos {
        grid-template-columns: minmax(0, 1fr);
      }
    }
    .tela-grafico {
      position: relative;
      height: 280px;
    }
    .vazio {
      margin: 8px 0 0;
    }
    .ranking {
      list-style: none;
      margin: 0;
      padding: 0;
      display: flex;
      flex-direction: column;
      gap: 12px;
    }
    .ranking li {
      display: flex;
      gap: 12px;
      align-items: flex-start;
    }
    .pos {
      width: 24px;
      flex: none;
      text-align: right;
      font-weight: 700;
      color: var(--mat-sys-on-surface-variant);
    }
    .info {
      flex: 1;
      min-width: 0;
    }
    .linha {
      display: flex;
      justify-content: space-between;
      gap: 8px;
    }
    .nome {
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .trilho {
      height: 6px;
      margin: 4px 0 2px;
      border-radius: 3px;
      background: var(--mat-sys-surface-container-high);
    }
    .preenchido {
      height: 100%;
      border-radius: 3px;
      background: var(--mat-sys-primary);
    }
    .ver-vendas {
      margin-top: 12px;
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
  protected readonly erro = signal('');

  protected readonly resumo = computed(() => resumir(this.porDia(), this.hoje()));
  private readonly serie = computed(() => serieDiaria(this.porDia(), this.hoje()));
  protected readonly semVendas14 = computed(() => this.serie().every((d) => d.faturamento === 0));
  protected readonly maxUnidades = computed(() =>
    Math.max(1, ...this.maisVendidos().map((p) => p.unidades)),
  );

  protected readonly dadosGrafico = computed<ChartConfiguration<'bar'>['data']>(() => {
    const serie = this.serie();
    const hoje = this.hoje();
    return {
      labels: serie.map((d) => diaCurto(d.dia)),
      datasets: [
        {
          label: 'Faturamento',
          data: serie.map((d) => Number(d.faturamento) / 100),
          // hoje em verde cheio; os outros dias mais claros
          backgroundColor: serie.map((d) => (d.dia === hoje ? VERDE : VERDE_CLARO)),
          hoverBackgroundColor: VERDE,
          borderRadius: 4,
          maxBarThickness: 36,
        },
      ],
    };
  });

  protected readonly opcoesGrafico: ChartConfiguration<'bar'>['options'] = {
    responsive: true,
    maintainAspectRatio: false,
    animation: false,
    scales: {
      x: { grid: { display: false } },
      y: {
        beginAtZero: true,
        ticks: { callback: (v) => reais(Math.round(Number(v) * 100)), maxTicksLimit: 6 },
      },
    },
    plugins: {
      tooltip: {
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
    return n === 0 ? 'nenhuma venda paga ainda' : n === 1 ? '1 venda paga' : `${n} vendas pagas`;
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
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.carregando.set(false);
    }
  }
}
