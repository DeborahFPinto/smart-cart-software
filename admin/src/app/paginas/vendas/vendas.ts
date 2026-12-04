import { DatePipe } from '@angular/common';
import {
  ChangeDetectionStrategy,
  Component,
  computed,
  effect,
  inject,
  OnInit,
  signal,
  viewChild,
} from '@angular/core';
import { FormControl, FormGroup, ReactiveFormsModule } from '@angular/forms';
import { MatButtonModule } from '@angular/material/button';
import { MatChipsModule } from '@angular/material/chips';
import { MatDatepickerModule } from '@angular/material/datepicker';
import { MatDialog } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatPaginator, MatPaginatorModule } from '@angular/material/paginator';
import { MatSort, MatSortModule } from '@angular/material/sort';
import { MatTableDataSource, MatTableModule } from '@angular/material/table';
import { MatTooltipModule } from '@angular/material/tooltip';
import { mensagemDeErro } from '../../core/erros';
import { diaCurto, diaSaoPaulo, reais, somarDias } from '../../core/formato';
import { Preco } from '../../core/preco';
import { STATUS_VENDA } from '../../core/regras';
import { Tela } from '../../core/tela';
import { StatusVenda, Venda } from '../../core/tipos';
import { VendaDetalhe } from './venda-detalhe';
import { LIMITE_VENDAS, VendasService } from './vendas.service';

function inicioDoDia(d: Date, somar = 0): Date {
  return new Date(d.getFullYear(), d.getMonth(), d.getDate() + somar);
}

interface GrupoDia {
  dia: string;
  titulo: string;
  vendas: Venda[];
}

const POR_VEZ = 40;

/** Vendas: filtro por período e status; detalhe com os itens. Celular: lista agrupada por dia. */
@Component({
  selector: 'app-vendas',
  imports: [
    DatePipe,
    ReactiveFormsModule,
    MatTableModule,
    MatSortModule,
    MatPaginatorModule,
    MatFormFieldModule,
    MatInputModule,
    MatChipsModule,
    MatDatepickerModule,
    MatButtonModule,
    MatIconModule,
    MatTooltipModule,
    Preco,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Vendas</h1>
        <button matIconButton (click)="carregar()" matTooltip="Atualizar" aria-label="Atualizar as vendas">
          <mat-icon>refresh</mat-icon>
        </button>
      </div>
      <p class="pagina-sub">
        @if (carregou()) {
          {{ vendas().length }} {{ vendas().length === 1 ? 'venda' : 'vendas' }} no período ·
          {{ pagas() }} {{ pagas() === 1 ? 'paga' : 'pagas' }}, somando <strong>{{ reais(faturamento()) }}</strong>
          @if (vendas().length >= limite) {
            · só as {{ limite }} mais recentes; diminua o período
          }
        }
      </p>

      <div class="ferramentas">
        <mat-form-field appearance="outline" subscriptSizing="dynamic" class="periodo">
          <mat-label>Período</mat-label>
          <mat-date-range-input [formGroup]="periodo" [rangePicker]="seletor">
            <input matStartDate formControlName="de" placeholder="De" />
            <input matEndDate formControlName="ate" placeholder="Até" (dateChange)="carregar()" />
          </mat-date-range-input>
          <mat-datepicker-toggle matIconSuffix [for]="seletor" />
          <mat-date-range-picker #seletor [touchUi]="tela.celular()" />
        </mat-form-field>

        <mat-chip-listbox
          class="status"
          aria-label="Filtrar por status"
          [value]="status()"
          (change)="filtrarStatus($event.value)"
          hideSingleSelectionIndicator
        >
          <mat-chip-option [value]="null" [selectable]="status() !== null">Todas</mat-chip-option>
          @for (s of statusOpcoes; track s) {
            <mat-chip-option [value]="s">{{ rotulosPlural[s] }}</mat-chip-option>
          }
        </mat-chip-listbox>
      </div>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <div class="caixa">
        @if (!carregou()) {
          <ul class="lista" aria-label="Carregando vendas" [hidden]="erro()">
            @for (i of esqueletos; track i) {
              <li class="item">
                <span class="item-texto">
                  <span class="esqueleto" style="width: 40%; height: 16px"></span>
                  <span class="esqueleto" style="width: 55%; height: 12px"></span>
                </span>
                <span class="esqueleto" style="width: 72px; height: 22px"></span>
              </li>
            }
          </ul>
        } @else if (tela.celular()) {
          @for (g of grupos(); track g.dia) {
            <h2 class="dia">{{ g.titulo }}</h2>
            <ul class="lista">
              @for (v of g.vendas; track v.id) {
                <li>
                  <button class="item" (click)="detalhar(v)">
                    <span class="item-texto">
                      <span class="item-titulo">{{ v.criado_em | date: 'HH:mm' }} · {{ v.carrinho_id }}</span>
                      <span class="item-linha">
                        @let selo = seloDe(v);
                        <span class="selo" [class]="selo.classe">{{ selo.rotulo }}</span>
                      </span>
                    </span>
                    <span class="item-fim" [class.apagado]="v.status !== 'pago'">
                      <app-preco [centavos]="v.total" />
                    </span>
                    <mat-icon class="seta" aria-hidden="true">chevron_right</mat-icon>
                  </button>
                </li>
              }
            </ul>
          } @empty {
            <p class="vazio">
              <strong>Nenhuma venda neste período</strong>
              Mude o período ou o status para ver outras vendas.
            </p>
          }
          @if (vendas().length > limiteLista()) {
            <div class="mais">
              <button matButton (click)="limiteLista.set(limiteLista() + porVez)">
                Mostrar mais ({{ vendas().length - limiteLista() }})
              </button>
            </div>
          }
        } @else {
          <table mat-table [dataSource]="tabela" matSort matSortActive="criado_em" matSortDirection="desc">
            <ng-container matColumnDef="criado_em">
              <th mat-header-cell *matHeaderCellDef mat-sort-header>Data</th>
              <td mat-cell *matCellDef="let v" class="sem-quebra">{{ v.criado_em | date: 'dd/MM/yyyy HH:mm' }}</td>
            </ng-container>
            <ng-container matColumnDef="status">
              <th mat-header-cell *matHeaderCellDef mat-sort-header>Status</th>
              <td mat-cell *matCellDef="let v">
                @let selo = seloDe(v);
                <span class="selo" [class]="selo.classe">{{ selo.rotulo }}</span>
              </td>
            </ng-container>
            <ng-container matColumnDef="carrinho_id">
              <th mat-header-cell *matHeaderCellDef mat-sort-header>Carrinho</th>
              <td mat-cell *matCellDef="let v">{{ v.carrinho_id }}</td>
            </ng-container>
            <ng-container matColumnDef="total">
              <th mat-header-cell *matHeaderCellDef mat-sort-header arrowPosition="before" class="num">Valor</th>
              <td mat-cell *matCellDef="let v" class="num" [class.apagado]="v.status !== 'pago'">
                <app-preco [centavos]="v.total" />
              </td>
            </ng-container>
            <ng-container matColumnDef="seta">
              <th mat-header-cell *matHeaderCellDef><span class="cdk-visually-hidden">Abrir</span></th>
              <td mat-cell *matCellDef="let v" class="coluna-seta"><mat-icon>chevron_right</mat-icon></td>
            </ng-container>
            <tr mat-header-row *matHeaderRowDef="colunas"></tr>
            <tr
              mat-row
              *matRowDef="let v; columns: colunas"
              class="clicavel"
              (click)="detalhar(v)"
              (keydown.enter)="detalhar(v)"
              tabindex="0"
            ></tr>
            <tr class="mat-row" *matNoDataRow>
              <td class="vazio" [attr.colspan]="colunas.length">
                <strong>Nenhuma venda neste período</strong>
                Mude o período ou o status para ver outras vendas.
              </td>
            </tr>
          </table>
          <mat-paginator [pageSizeOptions]="[25, 50, 100]" pageSize="25" showFirstLastButtons />
        }
      </div>
    </section>
  `,
  styles: `
    .periodo {
      flex: 0 1 300px;
    }
    .status {
      flex: 1 1 auto;
      --mat-chip-selected-container-color: var(--sc-vinho);
      --mat-chip-selected-label-text-color: #fff;
      --mat-chip-elevated-selected-container-color: var(--sc-vinho);
      --mat-chip-outline-color: var(--sc-fio);
    }
    td app-preco {
      font-size: 1.375rem;
    }
    .apagado {
      --sc-cor-preco: var(--sc-texto-2);
    }
    .coluna-seta {
      width: 48px;
      color: var(--sc-texto-2);
    }
    .dia {
      margin: 0;
      padding: 10px 16px 6px;
      font: var(--mat-sys-label-large);
      font-weight: 700;
      letter-spacing: 0.02em;
      color: var(--sc-vinho);
      background: var(--sc-rosa-claro);
      border-bottom: 1px solid var(--sc-fio);
    }
    .lista + .dia {
      border-top: 1px solid var(--sc-fio);
    }
    .seta {
      flex: none;
      color: var(--sc-texto-2);
      margin-right: -6px;
    }
    @media (max-width: 839px) {
      .periodo {
        flex: 1 1 100%;
      }
      /* Os filtros de status rolam de lado numa linha só, sem empurrar a lista */
      .status {
        flex: 1 1 100%;
        margin: 0 -16px;
        padding: 0 16px;
        overflow-x: auto;
        scrollbar-width: none;
      }
      .status ::ng-deep .mdc-evolution-chip-set__chips {
        flex-wrap: nowrap;
      }
    }
  `,
})
export class Vendas implements OnInit {
  private readonly servico = inject(VendasService);
  private readonly dialog = inject(MatDialog);
  protected readonly tela = inject(Tela);

  protected readonly reais = reais;
  protected readonly limite = LIMITE_VENDAS;
  protected readonly porVez = POR_VEZ;
  protected readonly esqueletos = [1, 2, 3, 4, 5, 6, 7];
  protected readonly statusOpcoes: StatusVenda[] = ['pago', 'aguardando', 'cancelado', 'expirado'];
  protected readonly rotulosPlural: Record<StatusVenda, string> = {
    pago: 'Pagas',
    aguardando: 'Aguardando',
    cancelado: 'Canceladas',
    expirado: 'Expiradas',
  };
  protected readonly colunas = ['criado_em', 'status', 'carrinho_id', 'total', 'seta'];

  protected readonly periodo = new FormGroup({
    de: new FormControl<Date | null>(inicioDoDia(new Date(), -29)),
    ate: new FormControl<Date | null>(inicioDoDia(new Date())),
  });
  protected readonly status = signal<StatusVenda | null>(null);

  protected readonly tabela = new MatTableDataSource<Venda>([]);
  protected readonly vendas = signal<Venda[]>([]);
  protected readonly carregou = signal(false);
  protected readonly erro = signal('');
  protected readonly limiteLista = signal(POR_VEZ);

  protected readonly pagas = computed(() => this.vendas().filter((v) => v.status === 'pago').length);
  protected readonly faturamento = computed(() =>
    this.vendas()
      .filter((v) => v.status === 'pago')
      .reduce((s, v) => s + v.total, 0),
  );
  /** Lista do celular: as mais recentes primeiro, agrupadas pelo dia (fuso de São Paulo). */
  protected readonly grupos = computed<GrupoDia[]>(() => {
    const hoje = diaSaoPaulo(new Date());
    const ontem = somarDias(hoje, -1);
    const grupos: GrupoDia[] = [];
    for (const v of this.vendas().slice(0, this.limiteLista())) {
      const dia = diaSaoPaulo(new Date(v.criado_em));
      let g = grupos.at(-1);
      if (!g || g.dia !== dia) {
        const titulo = dia === hoje ? 'Hoje' : dia === ontem ? 'Ontem' : diaCurto(dia);
        g = { dia, titulo, vendas: [] };
        grupos.push(g);
      }
      g.vendas.push(v);
    }
    return grupos;
  });

  private readonly sort = viewChild(MatSort);
  private readonly paginator = viewChild(MatPaginator);

  constructor() {
    effect(() => {
      this.tabela.sort = this.sort() ?? null;
      this.tabela.paginator = this.paginator() ?? null;
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected filtrarStatus(valor: StatusVenda | null | undefined): void {
    this.status.set(valor ?? null);
    void this.carregar();
  }

  protected async carregar(): Promise<void> {
    const { de, ate } = this.periodo.getRawValue();
    if (!de || !ate) return; // período ainda sendo escolhido
    this.erro.set('');
    try {
      const vendas = await this.servico.listar(inicioDoDia(de), inicioDoDia(ate, 1), this.status());
      vendas.sort((a, b) => b.criado_em.localeCompare(a.criado_em));
      this.vendas.set(vendas);
      this.tabela.data = vendas;
      this.limiteLista.set(POR_VEZ);
      this.carregou.set(true);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    }
  }

  protected seloDe(v: Venda): { rotulo: string; classe: string } {
    return STATUS_VENDA[v.status];
  }

  protected detalhar(v: Venda): void {
    this.dialog.open(VendaDetalhe, {
      data: v,
      width: this.tela.celular() ? '100vw' : '600px',
      maxWidth: this.tela.celular() ? '100vw' : '95vw',
      height: this.tela.celular() ? '100dvh' : undefined,
      panelClass: this.tela.celular() ? 'dialogo-cheio' : undefined,
      autoFocus: false,
    });
  }
}
