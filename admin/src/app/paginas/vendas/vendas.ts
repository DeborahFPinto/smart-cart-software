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
import { MatDatepickerModule } from '@angular/material/datepicker';
import { MatDialog } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatPaginator, MatPaginatorModule } from '@angular/material/paginator';
import { MatProgressBarModule } from '@angular/material/progress-bar';
import { MatSelectModule } from '@angular/material/select';
import { MatSort, MatSortModule } from '@angular/material/sort';
import { MatTableDataSource, MatTableModule } from '@angular/material/table';
import { mensagemDeErro } from '../../core/erros';
import { reais } from '../../core/formato';
import { STATUS_VENDA } from '../../core/regras';
import { StatusVenda, Venda } from '../../core/tipos';
import { VendaDetalhe } from './venda-detalhe';
import { LIMITE_VENDAS, VendasService } from './vendas.service';

function inicioDoDia(d: Date, somarDias = 0): Date {
  return new Date(d.getFullYear(), d.getMonth(), d.getDate() + somarDias);
}

/** Vendas: filtro por status e período; detalhe com os itens. */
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
    MatSelectModule,
    MatDatepickerModule,
    MatButtonModule,
    MatIconModule,
    MatProgressBarModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Vendas</h1>
        <button matButton (click)="carregar()" [disabled]="carregando()">
          <mat-icon>refresh</mat-icon> Atualizar
        </button>
      </div>

      <div class="filtros">
        <mat-form-field appearance="outline" subscriptSizing="dynamic">
          <mat-label>Período</mat-label>
          <mat-date-range-input [formGroup]="periodo" [rangePicker]="seletor">
            <input matStartDate formControlName="de" placeholder="De" />
            <input matEndDate formControlName="ate" placeholder="Até" (dateChange)="carregar()" />
          </mat-date-range-input>
          <mat-datepicker-toggle matIconSuffix [for]="seletor" />
          <mat-date-range-picker #seletor />
        </mat-form-field>
        <mat-form-field appearance="outline" subscriptSizing="dynamic">
          <mat-label>Status</mat-label>
          <mat-select [formControl]="status" (selectionChange)="carregar()">
            <mat-option [value]="null">Todos</mat-option>
            @for (s of statusOpcoes; track s) {
              <mat-option [value]="s">{{ rotulos[s].rotulo }}</mat-option>
            }
          </mat-select>
        </mat-form-field>
      </div>

      <p class="pagina-sub">
        {{ vendas().length }} vendas no período · {{ pagas() }} pagas, somando
        <strong>{{ reais(faturamento()) }}</strong>
        @if (vendas().length >= limite) {
          · mostrando só as {{ limite }} mais recentes; diminua o período
        }
      </p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <div class="tabela-caixa">
        @if (carregando()) {
          <mat-progress-bar mode="indeterminate" />
        }
        <table mat-table [dataSource]="tabela" matSort matSortActive="criado_em" matSortDirection="desc">
          <ng-container matColumnDef="criado_em">
            <th mat-header-cell *matHeaderCellDef mat-sort-header>Data</th>
            <td mat-cell *matCellDef="let v">{{ v.criado_em | date: 'dd/MM/yyyy HH:mm' }}</td>
          </ng-container>
          <ng-container matColumnDef="status">
            <th mat-header-cell *matHeaderCellDef mat-sort-header>Status</th>
            <td mat-cell *matCellDef="let v">
              @let selo = seloDe(v);
              <span class="selo" [class]="selo.classe">{{ selo.rotulo }}</span>
            </td>
          </ng-container>
          <ng-container matColumnDef="total">
            <th mat-header-cell *matHeaderCellDef mat-sort-header class="num">Valor</th>
            <td mat-cell *matCellDef="let v" class="num">{{ reais(v.total) }}</td>
          </ng-container>
          <ng-container matColumnDef="carrinho_id">
            <th mat-header-cell *matHeaderCellDef mat-sort-header>Carrinho</th>
            <td mat-cell *matCellDef="let v">{{ v.carrinho_id }}</td>
          </ng-container>
          <ng-container matColumnDef="seta">
            <th mat-header-cell *matHeaderCellDef></th>
            <td mat-cell *matCellDef="let v" class="seta"><mat-icon>chevron_right</mat-icon></td>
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
            <td class="tabela-vazia" [attr.colspan]="colunas.length">
              {{ carregando() ? 'Carregando…' : 'Nenhuma venda neste período.' }}
            </td>
          </tr>
        </table>
        <mat-paginator [pageSizeOptions]="[25, 50, 100]" pageSize="25" showFirstLastButtons />
      </div>
    </section>
  `,
  styles: `
    .filtros {
      display: flex;
      flex-wrap: wrap;
      gap: 12px;
      margin-bottom: 16px;
    }
    .filtros mat-form-field {
      width: min(280px, 100%);
    }
    .seta {
      width: 40px;
      color: var(--mat-sys-on-surface-variant);
    }
  `,
})
export class Vendas implements OnInit {
  private readonly servico = inject(VendasService);
  private readonly dialog = inject(MatDialog);

  protected readonly reais = reais;
  protected readonly rotulos = STATUS_VENDA;
  protected readonly limite = LIMITE_VENDAS;
  protected readonly statusOpcoes: StatusVenda[] = ['pago', 'aguardando', 'cancelado', 'expirado'];
  protected readonly colunas = ['criado_em', 'status', 'total', 'carrinho_id', 'seta'];

  protected readonly periodo = new FormGroup({
    de: new FormControl<Date | null>(inicioDoDia(new Date(), -29)),
    ate: new FormControl<Date | null>(inicioDoDia(new Date())),
  });
  protected readonly status = new FormControl<StatusVenda | null>(null);

  protected readonly tabela = new MatTableDataSource<Venda>([]);
  protected readonly vendas = signal<Venda[]>([]);
  protected readonly pagas = computed(() => this.vendas().filter((v) => v.status === 'pago').length);
  protected readonly faturamento = computed(() =>
    this.vendas()
      .filter((v) => v.status === 'pago')
      .reduce((s, v) => s + v.total, 0),
  );
  protected readonly carregando = signal(true);
  protected readonly erro = signal('');

  private readonly sort = viewChild.required(MatSort);
  private readonly paginator = viewChild.required(MatPaginator);

  constructor() {
    effect(() => {
      this.tabela.sort = this.sort();
      this.tabela.paginator = this.paginator();
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected async carregar(): Promise<void> {
    const { de, ate } = this.periodo.getRawValue();
    if (!de || !ate) return; // período ainda sendo escolhido
    this.carregando.set(true);
    this.erro.set('');
    try {
      const vendas = await this.servico.listar(
        inicioDoDia(de),
        inicioDoDia(ate, 1),
        this.status.value,
      );
      this.vendas.set(vendas);
      this.tabela.data = vendas;
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.carregando.set(false);
    }
  }

  protected seloDe(v: Venda): { rotulo: string; classe: string } {
    return STATUS_VENDA[v.status];
  }

  protected detalhar(v: Venda): void {
    this.dialog.open(VendaDetalhe, { data: v, width: '640px', maxWidth: '95vw' });
  }
}
