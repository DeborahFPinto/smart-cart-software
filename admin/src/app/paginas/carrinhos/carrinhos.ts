import { DatePipe } from '@angular/common';
import {
  ChangeDetectionStrategy,
  Component,
  computed,
  DestroyRef,
  inject,
  OnInit,
  signal,
} from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MatIconModule } from '@angular/material/icon';
import { MatTooltipModule } from '@angular/material/tooltip';
import { mensagemDeErro } from '../../core/erros';
import { haQuantoTempo } from '../../core/formato';
import { carrinhoOnline } from '../../core/regras';
import { Carrinho } from '../../core/tipos';
import { CarrinhosService } from './carrinhos.service';

interface CartaoCarrinho extends Carrinho {
  online: boolean;
  visto: string;
  iconeBateria: string;
}

function iconeBateria(b: number | null): string {
  if (b === null) return 'battery_unknown';
  if (b < 15) return 'battery_alert';
  if (b < 50) return 'battery_3_bar';
  if (b < 90) return 'battery_5_bar';
  return 'battery_full';
}

/** Carrinhos cadastrados: online (contato há menos de 10 min), bateria e versão do firmware. */
@Component({
  selector: 'app-carrinhos',
  imports: [DatePipe, MatButtonModule, MatIconModule, MatTooltipModule],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Carrinhos</h1>
        <button matIconButton (click)="carregar()" matTooltip="Atualizar" aria-label="Atualizar os carrinhos">
          <mat-icon>refresh</mat-icon>
        </button>
      </div>
      <p class="pagina-sub">
        Ligado, o carrinho dá sinal a cada 5 min; 10 min sem sinal = offline. Atualiza sozinho a cada minuto.
      </p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }
      <div class="grade">
        @if (carregando() && cartoes().length === 0 && !erro()) {
          @for (i of [1, 2]; track i) {
            <article class="cartao" aria-hidden="true">
              <span class="esqueleto" style="width: 50%; height: 20px; margin-bottom: 20px"></span>
              <span class="esqueleto" style="width: 80%; margin-bottom: 12px"></span>
              <span class="esqueleto" style="width: 60%; margin-bottom: 12px"></span>
              <span class="esqueleto" style="width: 40%"></span>
            </article>
          }
        }
        @for (c of cartoes(); track c.id) {
          <article class="cartao" [class.off]="!c.online">
            <header>
              <mat-icon class="icone">shopping_cart</mat-icon>
              <h2>{{ c.id }}</h2>
              <span class="selo" [class.ok]="c.online">
                <span class="ponto"></span>{{ c.online ? 'Online' : 'Offline' }}
              </span>
            </header>
            <dl>
              <dt>Último contato</dt>
              <dd [title]="c.ultimo_contato ? (c.ultimo_contato | date: 'dd/MM/yyyy HH:mm:ss') : ''">
                {{ c.visto }}
              </dd>
              <dt>Bateria</dt>
              <dd class="bateria" [class.critica]="c.bateria !== null && c.bateria < 15">
                <mat-icon>{{ c.iconeBateria }}</mat-icon>
                {{ c.bateria === null ? 'sem medição' : c.bateria + '%' }}
              </dd>
              <dt>Firmware</dt>
              <dd class="mono">{{ c.fw ?? '—' }}</dd>
            </dl>
          </article>
        } @empty {
          @if (!carregando()) {
            <p class="tabela-vazia">
              Nenhum carrinho cadastrado. Cadastre com <span class="mono">python tools/novo_carrinho.py carrinho-01</span>.
            </p>
          }
        }
      </div>
    </section>
  `,
  styles: `
    .grade {
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(260px, 1fr));
      gap: 16px;
    }
    .cartao {
      padding: 16px 20px 18px;
      border-radius: 20px;
      border: 1px solid var(--sc-fio);
      background: var(--mat-sys-surface);
    }
    .cartao:not(.off) {
      border-color: transparent;
      box-shadow: inset 0 0 0 2px var(--sc-vinho);
    }
    header {
      display: flex;
      align-items: center;
      gap: 10px;
      margin-bottom: 12px;
    }
    .icone {
      color: var(--sc-vinho);
      font-variation-settings: 'FILL' 1;
    }
    .off .icone {
      color: var(--sc-texto-2);
      font-variation-settings: 'FILL' 0;
    }
    h2 {
      font-family: var(--sc-cartaz);
      font-size: 1.5rem;
      font-weight: 400;
      color: var(--sc-vinho);
      margin: 0;
      flex: 1;
    }
    .ponto {
      width: 8px;
      height: 8px;
      border-radius: 50%;
      background: currentColor;
    }
    dl {
      display: grid;
      grid-template-columns: max-content 1fr;
      gap: 8px 16px;
      margin: 0;
    }
    dt {
      color: var(--sc-texto-2);
    }
    dd {
      margin: 0;
    }
    .bateria {
      display: flex;
      align-items: center;
      gap: 4px;
    }
    .bateria mat-icon {
      font-size: 20px;
      width: 20px;
      height: 20px;
    }
    .critica {
      color: var(--sc-erro);
      font-weight: 500;
    }
  `,
})
export class Carrinhos implements OnInit {
  private readonly servico = inject(CarrinhosService);
  private readonly carrinhos = signal<Carrinho[]>([]);
  private readonly agora = signal(new Date());
  protected readonly carregando = signal(true);
  protected readonly erro = signal('');

  protected readonly cartoes = computed<CartaoCarrinho[]>(() => {
    const agora = this.agora();
    return this.carrinhos().map((c) => ({
      ...c,
      online: carrinhoOnline(c.ultimo_contato, agora),
      visto: c.ultimo_contato ? haQuantoTempo(new Date(c.ultimo_contato), agora) : 'nunca',
      iconeBateria: iconeBateria(c.bateria),
    }));
  });

  constructor() {
    const id = setInterval(() => void this.carregar(), 60_000);
    inject(DestroyRef).onDestroy(() => clearInterval(id));
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected async carregar(): Promise<void> {
    this.carregando.set(true);
    this.erro.set('');
    try {
      this.carrinhos.set(await this.servico.listar());
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.agora.set(new Date());
      this.carregando.set(false);
    }
  }
}
