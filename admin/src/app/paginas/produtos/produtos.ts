import {
  ChangeDetectionStrategy,
  Component,
  effect,
  inject,
  OnInit,
  signal,
  viewChild,
} from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MatDialog } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatPaginator, MatPaginatorModule } from '@angular/material/paginator';
import { MatProgressBarModule } from '@angular/material/progress-bar';
import { MatSnackBar } from '@angular/material/snack-bar';
import { MatSort, MatSortModule } from '@angular/material/sort';
import { MatTableDataSource, MatTableModule } from '@angular/material/table';
import { MatTooltipModule } from '@angular/material/tooltip';
import { firstValueFrom } from 'rxjs';
import { mensagemDeErro } from '../../core/erros';
import { normalizarBusca, reais } from '../../core/formato';
import { ESTOQUE_BAIXO, nivelEstoque } from '../../core/regras';
import { Produto } from '../../core/tipos';
import { ProdutoDialogo } from './produto-dialogo';
import { ProdutosService } from './produtos.service';

/** Cadastro de produtos: lista com busca, ordenação e paginação; criar e editar num diálogo. */
@Component({
  selector: 'app-produtos',
  imports: [
    MatTableModule,
    MatSortModule,
    MatPaginatorModule,
    MatFormFieldModule,
    MatInputModule,
    MatButtonModule,
    MatIconModule,
    MatProgressBarModule,
    MatTooltipModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Produtos</h1>
        <mat-form-field appearance="outline" class="busca" subscriptSizing="dynamic">
          <mat-icon matPrefix>search</mat-icon>
          <input
            matInput
            placeholder="Buscar por nome ou SKU"
            (input)="buscar($any($event.target).value)"
            aria-label="Buscar produto"
          />
        </mat-form-field>
        <button matButton="filled" (click)="abrir(null)">
          <mat-icon>add</mat-icon> Novo produto
        </button>
      </div>
      <p class="pagina-sub">
        {{ total() }} produtos
        @if (estoqueBaixo() > 0) {
          · <span class="alerta">{{ estoqueBaixo() }} com estoque baixo (≤ {{ limiteEstoque }})</span>
        }
        @if (versao() !== null) {
          · catálogo na versão {{ versao() }} (os carrinhos atualizam em até 5 min)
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
        <table mat-table [dataSource]="tabela" matSort matSortActive="nome" matSortDirection="asc">
          <ng-container matColumnDef="nome">
            <th mat-header-cell *matHeaderCellDef mat-sort-header>Nome</th>
            <td mat-cell *matCellDef="let p">
              <span [class.inativo]="!p.ativo">{{ p.nome }}</span>
              @if (!p.ativo) {
                <span class="selo">inativo</span>
              }
            </td>
          </ng-container>
          <ng-container matColumnDef="sku">
            <th mat-header-cell *matHeaderCellDef mat-sort-header>SKU</th>
            <td mat-cell *matCellDef="let p" class="mono">{{ p.sku }}</td>
          </ng-container>
          <ng-container matColumnDef="preco">
            <th mat-header-cell *matHeaderCellDef mat-sort-header class="num">Preço</th>
            <td mat-cell *matCellDef="let p" class="num">{{ reais(p.preco) }}</td>
          </ng-container>
          <ng-container matColumnDef="estoque">
            <th mat-header-cell *matHeaderCellDef mat-sort-header class="num">Estoque</th>
            <td mat-cell *matCellDef="let p" class="num">
              @switch (nivelEstoque(p.estoque)) {
                @case ('negativo') {
                  <span class="selo erro" matTooltip="Estoque negativo: confira a contagem">{{ p.estoque }}</span>
                }
                @case ('baixo') {
                  <span class="selo aviso" matTooltip="Estoque baixo">{{ p.estoque }}</span>
                }
                @default {
                  {{ p.estoque }}
                }
              }
            </td>
          </ng-container>
          <ng-container matColumnDef="acoes">
            <th mat-header-cell *matHeaderCellDef></th>
            <td mat-cell *matCellDef="let p" class="acoes">
              <button
                matIconButton
                (click)="abrir(p); $event.stopPropagation()"
                matTooltip="Editar"
                [attr.aria-label]="'Editar ' + p.nome"
              >
                <mat-icon>edit</mat-icon>
              </button>
            </td>
          </ng-container>

          <tr mat-header-row *matHeaderRowDef="colunas"></tr>
          <tr mat-row *matRowDef="let p; columns: colunas" class="clicavel" (click)="abrir(p)"></tr>
          <tr class="mat-row" *matNoDataRow>
            <td class="tabela-vazia" [attr.colspan]="colunas.length">
              @if (carregando()) {
                Carregando…
              } @else if (busca()) {
                Nenhum produto encontrado para "{{ busca() }}".
              } @else {
                Nenhum produto cadastrado ainda.
              }
            </td>
          </tr>
        </table>
        <mat-paginator [pageSizeOptions]="[10, 25, 50, 100]" pageSize="25" showFirstLastButtons />
      </div>
    </section>
  `,
  styles: `
    .busca {
      width: min(320px, 100%);
    }
    .inativo {
      color: var(--mat-sys-on-surface-variant);
      text-decoration: line-through;
      margin-right: 8px;
    }
    .alerta {
      color: #6b4b00;
      font-weight: 500;
    }
    .acoes {
      width: 56px;
      text-align: right;
    }
  `,
})
export class Produtos implements OnInit {
  private readonly servico = inject(ProdutosService);
  private readonly dialog = inject(MatDialog);
  private readonly aviso = inject(MatSnackBar);

  protected readonly reais = reais;
  protected readonly nivelEstoque = nivelEstoque;
  protected readonly limiteEstoque = ESTOQUE_BAIXO;
  protected readonly estoqueBaixo = signal(0);
  protected readonly colunas = ['nome', 'sku', 'preco', 'estoque', 'acoes'];
  protected readonly tabela = new MatTableDataSource<Produto>([]);
  protected readonly carregando = signal(true);
  protected readonly erro = signal('');
  protected readonly busca = signal('');
  protected readonly total = signal(0);
  protected readonly versao = signal<number | null>(null);

  private readonly sort = viewChild.required(MatSort);
  private readonly paginator = viewChild.required(MatPaginator);

  constructor() {
    this.tabela.filterPredicate = (p, termo) => normalizarBusca(`${p.nome} ${p.sku}`).includes(termo);
    this.tabela.sortingDataAccessor = (p, coluna) => {
      const v = p[coluna as keyof Produto];
      return typeof v === 'string' ? normalizarBusca(v) : Number(v);
    };
    effect(() => {
      this.tabela.sort = this.sort();
      this.tabela.paginator = this.paginator();
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected async carregar(): Promise<void> {
    this.carregando.set(true);
    this.erro.set('');
    try {
      const [produtos, versao] = await Promise.all([
        this.servico.listar(),
        this.servico.versaoCatalogo(),
      ]);
      this.tabela.data = produtos;
      this.total.set(produtos.length);
      this.estoqueBaixo.set(produtos.filter((p) => nivelEstoque(p.estoque) !== 'ok').length);
      this.versao.set(versao);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.carregando.set(false);
    }
  }

  protected buscar(texto: string): void {
    this.busca.set(texto.trim());
    this.tabela.filter = normalizarBusca(texto);
    this.tabela.paginator?.firstPage();
  }

  protected async abrir(produto: Produto | null): Promise<void> {
    const ref = this.dialog.open(ProdutoDialogo, { data: produto, width: '520px', autoFocus: false });
    if (await firstValueFrom(ref.afterClosed())) {
      this.aviso.open(produto ? 'Produto atualizado.' : 'Produto criado.', 'OK', { duration: 3000 });
      await this.carregar();
    }
  }
}
