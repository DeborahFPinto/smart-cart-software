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
import { MatButtonModule } from '@angular/material/button';
import { MatDialog } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatPaginator, MatPaginatorModule } from '@angular/material/paginator';
import { MatSnackBar } from '@angular/material/snack-bar';
import { MatSort, MatSortModule } from '@angular/material/sort';
import { MatTableDataSource, MatTableModule } from '@angular/material/table';
import { MatTooltipModule } from '@angular/material/tooltip';
import { firstValueFrom } from 'rxjs';
import { opcoesDialogo } from '../../core/dialogo';
import { mensagemDeErro } from '../../core/erros';
import { normalizarBusca } from '../../core/formato';
import { Preco } from '../../core/preco';
import { nivelEstoque } from '../../core/regras';
import { Tela } from '../../core/tela';
import { Produto } from '../../core/tipos';
import { ProdutoDialogo } from './produto-dialogo';
import { ProdutosService } from './produtos.service';

const POR_VEZ = 30;

/** Produtos: busca, preço e estoque. Computador: tabela com ordenação. Celular: lista de toque. */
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
    MatTooltipModule,
    Preco,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Produtos</h1>
        @if (!tela.celular()) {
          <button matButton="filled" (click)="abrir(null)">
            <mat-icon>add</mat-icon> Novo produto
          </button>
        }
      </div>
      <p class="pagina-sub">
        @if (carregou()) {
          {{ total() }} produtos
          @if (estoqueBaixo() > 0) {
            · <strong class="alerta">{{ estoqueBaixo() }} com estoque baixo</strong>
          }
          @if (versao() !== null) {
            · catálogo na versão {{ versao() }}
          }
        }
      </p>

      <div class="ferramentas">
        <mat-form-field appearance="outline" class="busca" subscriptSizing="dynamic">
          <mat-icon matPrefix>search</mat-icon>
          <input
            matInput
            type="search"
            placeholder="Buscar por nome ou SKU"
            (input)="buscar($any($event.target).value)"
            aria-label="Buscar produto"
            enterkeyhint="search"
          />
        </mat-form-field>
      </div>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <div class="caixa">
        @if (!carregou()) {
          <ul class="lista" aria-label="Carregando produtos" [hidden]="erro()">
            @for (i of esqueletos; track i) {
              <li class="item esqueleto-item">
                <span class="item-texto">
                  <span class="esqueleto" style="width: 55%; height: 16px"></span>
                  <span class="esqueleto" style="width: 35%; height: 12px"></span>
                </span>
                <span class="esqueleto" style="width: 64px; height: 22px"></span>
              </li>
            }
          </ul>
        } @else if (tela.celular()) {
          <ul class="lista">
            @for (p of visiveis(); track p.id) {
              <li>
                <button class="item" (click)="abrir(p)" [attr.aria-label]="'Editar ' + p.nome">
                  <span class="item-texto">
                    <span class="item-titulo" [class.riscado]="!p.ativo">{{ p.nome }}</span>
                    <span class="item-linha">
                      <span class="mono">{{ p.sku }}</span>
                      <span [class]="'selo ' + classeEstoque(p.estoque)">{{ textoEstoque(p.estoque) }}</span>
                      @if (!p.ativo) {
                        <span class="selo">inativo</span>
                      }
                    </span>
                  </span>
                  <span class="item-fim">
                    <app-preco [centavos]="p.preco" />
                  </span>
                </button>
              </li>
            } @empty {
              <li class="vazio">
                @if (busca()) {
                  <strong>Nada encontrado</strong>
                  Nenhum produto com "{{ busca() }}" no nome ou no SKU.
                } @else {
                  <strong>Nenhum produto ainda</strong>
                  Toque em "Novo produto" para cadastrar o primeiro.
                }
              </li>
            }
          </ul>
          @if (filtrados().length > limite()) {
            <div class="mais">
              <button matButton (click)="limite.set(limite() + porVez)">
                Mostrar mais ({{ filtrados().length - limite() }})
              </button>
            </div>
          }
        } @else {
          <table mat-table [dataSource]="tabela" matSort matSortActive="nome" matSortDirection="asc">
            <ng-container matColumnDef="nome">
              <th mat-header-cell *matHeaderCellDef mat-sort-header>Nome</th>
              <td mat-cell *matCellDef="let p">
                <span class="nome" [class.riscado]="!p.ativo">{{ p.nome }}</span>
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
              <th mat-header-cell *matHeaderCellDef mat-sort-header arrowPosition="before" class="num">Preço</th>
              <td mat-cell *matCellDef="let p" class="num"><app-preco [centavos]="p.preco" /></td>
            </ng-container>
            <ng-container matColumnDef="estoque">
              <th mat-header-cell *matHeaderCellDef mat-sort-header arrowPosition="before" class="num">Estoque</th>
              <td mat-cell *matCellDef="let p" class="num">
                <span [class]="'selo ' + classeEstoque(p.estoque)">{{ p.estoque }}</span>
              </td>
            </ng-container>
            <ng-container matColumnDef="acoes">
              <th mat-header-cell *matHeaderCellDef><span class="cdk-visually-hidden">Ações</span></th>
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
              <td class="vazio" [attr.colspan]="colunas.length">
                @if (busca()) {
                  <strong>Nada encontrado</strong>
                  Nenhum produto com "{{ busca() }}" no nome ou no SKU.
                } @else {
                  <strong>Nenhum produto ainda</strong>
                  Use "Novo produto" para cadastrar o primeiro.
                }
              </td>
            </tr>
          </table>
          <mat-paginator [pageSizeOptions]="[10, 25, 50, 100]" pageSize="25" showFirstLastButtons />
        }
      </div>
    </section>

    @if (tela.celular()) {
      <button matFab extended class="acao-flutuante" (click)="abrir(null)">
        <mat-icon>add</mat-icon> Novo produto
      </button>
    }
  `,
  styles: `
    .alerta {
      color: var(--sc-aviso);
      font-weight: 600;
    }
    .riscado {
      color: var(--sc-texto-2);
      text-decoration: line-through;
    }
    .nome {
      margin-right: 8px;
      font-weight: 500;
    }
    .acoes {
      width: 64px;
      text-align: right;
    }
    td app-preco {
      font-size: 1.375rem;
    }
    .esqueleto-item {
      pointer-events: none;
    }
    .esqueleto-item .item-texto {
      gap: 8px;
    }
    /* Espaço para o botão flutuante não cobrir o último item */
    @media (max-width: 839px) {
      .pagina {
        padding-bottom: 96px;
      }
    }
  `,
})
export class Produtos implements OnInit {
  private readonly servico = inject(ProdutosService);
  private readonly dialog = inject(MatDialog);
  private readonly aviso = inject(MatSnackBar);
  protected readonly tela = inject(Tela);

  protected readonly porVez = POR_VEZ;
  protected readonly esqueletos = [1, 2, 3, 4, 5, 6, 7];
  protected readonly colunas = ['nome', 'sku', 'preco', 'estoque', 'acoes'];
  protected readonly tabela = new MatTableDataSource<Produto>([]);

  private readonly produtos = signal<Produto[]>([]);
  protected readonly carregou = signal(false);
  protected readonly erro = signal('');
  protected readonly busca = signal('');
  protected readonly versao = signal<number | null>(null);
  protected readonly limite = signal(POR_VEZ);

  protected readonly total = computed(() => this.produtos().length);
  protected readonly estoqueBaixo = computed(
    () => this.produtos().filter((p) => nivelEstoque(p.estoque) !== 'ok').length,
  );
  /** Lista do celular: filtrada pela busca, em ordem alfabética. */
  protected readonly filtrados = computed(() => {
    const termo = normalizarBusca(this.busca());
    return this.produtos()
      .filter((p) => !termo || normalizarBusca(`${p.nome} ${p.sku}`).includes(termo))
      .sort((a, b) => a.nome.localeCompare(b.nome, 'pt-BR'));
  });
  protected readonly visiveis = computed(() => this.filtrados().slice(0, this.limite()));

  // Só existem no layout de computador.
  private readonly sort = viewChild(MatSort);
  private readonly paginator = viewChild(MatPaginator);

  constructor() {
    this.tabela.filterPredicate = (p, termo) => normalizarBusca(`${p.nome} ${p.sku}`).includes(termo);
    this.tabela.sortingDataAccessor = (p, coluna) => {
      const v = p[coluna as keyof Produto];
      return typeof v === 'string' ? normalizarBusca(v) : Number(v);
    };
    effect(() => {
      this.tabela.sort = this.sort() ?? null;
      this.tabela.paginator = this.paginator() ?? null;
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected classeEstoque(estoque: number): string {
    return { ok: 'ok', baixo: 'aviso', negativo: 'erro' }[nivelEstoque(estoque)];
  }

  protected textoEstoque(estoque: number): string {
    const nivel = nivelEstoque(estoque);
    if (nivel === 'negativo') return `estoque ${estoque}`;
    if (nivel === 'baixo') return `só ${estoque} em estoque`;
    return `${estoque} em estoque`;
  }

  protected async carregar(): Promise<void> {
    this.erro.set('');
    try {
      const [produtos, versao] = await Promise.all([
        this.servico.listar(),
        this.servico.versaoCatalogo(),
      ]);
      this.produtos.set(produtos);
      this.tabela.data = produtos;
      this.versao.set(versao);
      this.carregou.set(true);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    }
  }

  protected buscar(texto: string): void {
    this.busca.set(texto.trim());
    this.limite.set(POR_VEZ);
    this.tabela.filter = normalizarBusca(texto);
    this.tabela.paginator?.firstPage();
  }

  protected async abrir(produto: Produto | null): Promise<void> {
    const ref = this.dialog.open(ProdutoDialogo, opcoesDialogo(this.tela.celular(), produto));
    if (await firstValueFrom(ref.afterClosed())) {
      this.aviso.open(produto ? 'Produto atualizado.' : 'Produto criado.', 'OK', { duration: 3000 });
      await this.carregar();
    }
  }
}

