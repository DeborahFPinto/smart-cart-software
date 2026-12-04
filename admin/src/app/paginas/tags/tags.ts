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
import { MatButtonModule } from '@angular/material/button';
import { MatDialog } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatMenuModule } from '@angular/material/menu';
import { MatPaginator, MatPaginatorModule } from '@angular/material/paginator';
import { MatSnackBar } from '@angular/material/snack-bar';
import { MatSort, MatSortModule } from '@angular/material/sort';
import { MatTableDataSource, MatTableModule } from '@angular/material/table';
import { MatTabsModule } from '@angular/material/tabs';
import { MatTooltipModule } from '@angular/material/tooltip';
import { firstValueFrom } from 'rxjs';
import { confirmar } from '../../core/confirmar';
import { opcoesDialogo } from '../../core/dialogo';
import { mensagemDeErro } from '../../core/erros';
import { epcLegivel, haQuantoTempo, normalizarBusca } from '../../core/formato';
import { Tela } from '../../core/tela';
import { Produto, Tag, TagDesconhecida } from '../../core/tipos';
import { ProdutosService } from '../produtos/produtos.service';
import { DadosTagDialogo, TagDialogo } from './tag-dialogo';
import { TagsService } from './tags.service';

const POR_VEZ = 40;

/** Tags RFID: EPC -> produto, e as tags lidas pelos carrinhos que ainda não têm produto. */
@Component({
  selector: 'app-tags',
  imports: [
    DatePipe,
    MatTabsModule,
    MatTableModule,
    MatSortModule,
    MatPaginatorModule,
    MatFormFieldModule,
    MatInputModule,
    MatButtonModule,
    MatIconModule,
    MatMenuModule,
    MatTooltipModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Tags</h1>
        <button matIconButton (click)="carregar()" matTooltip="Atualizar" aria-label="Atualizar as tags">
          <mat-icon>refresh</mat-icon>
        </button>
        @if (!tela.celular()) {
          <button matButton="filled" (click)="abrir({ modo: 'nova' })" [disabled]="!carregou()">
            <mat-icon>add</mat-icon> Adicionar tag
          </button>
        }
      </div>
      <p class="pagina-sub">Cada etiqueta RFID (EPC) aponta para um produto.</p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <mat-tab-group
        [(selectedIndex)]="aba"
        animationDuration="0ms"
        [mat-stretch-tabs]="tela.celular()"
        class="abas"
      >
        <mat-tab>
          <ng-template mat-tab-label>
            Cadastradas
            <span class="contagem">{{ carregou() ? totalTags() : '' }}</span>
          </ng-template>

          <div class="aba">
            <div class="ferramentas">
              <mat-form-field appearance="outline" class="busca" subscriptSizing="dynamic">
                <mat-icon matPrefix>search</mat-icon>
                <input
                  matInput
                  type="search"
                  placeholder="Buscar por EPC, produto ou SKU"
                  (input)="buscar($any($event.target).value)"
                  aria-label="Buscar tag"
                  enterkeyhint="search"
                />
              </mat-form-field>
            </div>

            <div class="caixa">
              @if (!carregou()) {
                <ul class="lista" aria-label="Carregando tags" [hidden]="erro()">
                  @for (i of esqueletos; track i) {
                    <li class="item">
                      <span class="item-texto">
                        <span class="esqueleto" style="width: 50%; height: 16px"></span>
                        <span class="esqueleto" style="width: 70%; height: 12px"></span>
                      </span>
                    </li>
                  }
                </ul>
              } @else if (tela.celular()) {
                <ul class="lista">
                  @for (t of visiveis(); track t.epc) {
                    <li class="item">
                      <span class="item-texto">
                        <span class="item-titulo">{{ t.produtos?.nome ?? 'Produto removido' }}</span>
                        <span class="item-linha"><span class="mono">{{ epcLegivel(t.epc) }}</span></span>
                      </span>
                      <button
                        matIconButton
                        [matMenuTriggerFor]="acoes"
                        [attr.aria-label]="'Ações da tag de ' + (t.produtos?.nome ?? '')"
                      >
                        <mat-icon>more_vert</mat-icon>
                      </button>
                      <mat-menu #acoes="matMenu" xPosition="before">
                        <button mat-menu-item (click)="abrir({ modo: 'trocar', epc: t.epc, produtoId: t.produto_id })">
                          <mat-icon>swap_horiz</mat-icon> Trocar o produto
                        </button>
                        <button mat-menu-item (click)="excluir(t)">
                          <mat-icon>delete</mat-icon> Excluir a tag
                        </button>
                      </mat-menu>
                    </li>
                  } @empty {
                    <li class="vazio">
                      @if (busca()) {
                        <strong>Nada encontrado</strong>
                        Nenhuma tag com "{{ busca() }}".
                      } @else {
                        <strong>Nenhuma tag cadastrada</strong>
                        Toque em "Adicionar tag" ou passe uma etiqueta perto de um carrinho ligado.
                      }
                    </li>
                  }
                </ul>
                @if (filtradas().length > limite()) {
                  <div class="mais">
                    <button matButton (click)="limite.set(limite() + porVez)">
                      Mostrar mais ({{ filtradas().length - limite() }})
                    </button>
                  </div>
                }
              } @else {
                <table mat-table [dataSource]="tabela" matSort matSortActive="criado_em" matSortDirection="desc">
                  <ng-container matColumnDef="produto">
                    <th mat-header-cell *matHeaderCellDef mat-sort-header>Produto</th>
                    <td mat-cell *matCellDef="let t">
                      <span class="produto">{{ t.produtos?.nome }}</span>
                      <span class="sutil mono">{{ t.produtos?.sku }}</span>
                    </td>
                  </ng-container>
                  <ng-container matColumnDef="epc">
                    <th mat-header-cell *matHeaderCellDef mat-sort-header>EPC</th>
                    <td mat-cell *matCellDef="let t" class="mono">{{ epcLegivel(t.epc) }}</td>
                  </ng-container>
                  <ng-container matColumnDef="criado_em">
                    <th mat-header-cell *matHeaderCellDef mat-sort-header>Cadastrada em</th>
                    <td mat-cell *matCellDef="let t" class="sem-quebra">
                      {{ t.criado_em | date: 'dd/MM/yyyy HH:mm' }}
                    </td>
                  </ng-container>
                  <ng-container matColumnDef="acoes">
                    <th mat-header-cell *matHeaderCellDef><span class="cdk-visually-hidden">Ações</span></th>
                    <td mat-cell *matCellDef="let t" class="acoes">
                      <button
                        matIconButton
                        (click)="abrir({ modo: 'trocar', epc: t.epc, produtoId: t.produto_id })"
                        matTooltip="Trocar o produto"
                        aria-label="Trocar o produto"
                      >
                        <mat-icon>swap_horiz</mat-icon>
                      </button>
                      <button matIconButton (click)="excluir(t)" matTooltip="Excluir" aria-label="Excluir a tag">
                        <mat-icon>delete</mat-icon>
                      </button>
                    </td>
                  </ng-container>
                  <tr mat-header-row *matHeaderRowDef="colunas"></tr>
                  <tr mat-row *matRowDef="let t; columns: colunas"></tr>
                  <tr class="mat-row" *matNoDataRow>
                    <td class="vazio" [attr.colspan]="colunas.length">
                      @if (busca()) {
                        <strong>Nada encontrado</strong>
                        Nenhuma tag com "{{ busca() }}".
                      } @else {
                        <strong>Nenhuma tag cadastrada</strong>
                        Use "Adicionar tag" ou passe uma etiqueta perto de um carrinho ligado.
                      }
                    </td>
                  </tr>
                </table>
                <mat-paginator [pageSizeOptions]="[25, 50, 100]" pageSize="25" showFirstLastButtons />
              }
            </div>
          </div>
        </mat-tab>

        <mat-tab>
          <ng-template mat-tab-label>
            Lidas, sem produto
            @if (desconhecidas().length > 0) {
              <span class="contagem destaque">{{ desconhecidas().length }}</span>
            }
          </ng-template>

          <div class="aba">
            <p class="explica">
              Etiqueta nova, sem cabo: passe-a perto de um carrinho ligado. Em até 5 min ela aparece aqui; escolha
              o produto e o carrinho passa a reconhecê-la na sincronização seguinte.
            </p>
            @if (carregou() && desconhecidas().length === 0) {
              <div class="caixa">
                <p class="vazio">
                  <strong>Nenhuma etiqueta esperando</strong>
                  Todas as etiquetas lidas pelos carrinhos já têm produto.
                </p>
              </div>
            } @else {
              <ul class="pendentes">
                @for (t of desconhecidas(); track t.epc) {
                  <li class="pendente">
                    <div class="pendente-texto">
                      <span class="mono epc">{{ epcLegivel(t.epc) }}</span>
                      <span class="sutil" [title]="t.visto_em | date: 'dd/MM/yyyy HH:mm'">
                        Lida por {{ t.carrinho_id ?? 'um carrinho' }} · {{ haQuanto(t.visto_em) }}
                      </span>
                    </div>
                    <div class="pendente-acoes">
                      <button matButton (click)="descartar(t)">Descartar</button>
                      <button matButton="filled" (click)="abrir({ modo: 'associar', epc: t.epc })">
                        Escolher produto
                      </button>
                    </div>
                  </li>
                }
              </ul>
            }
          </div>
        </mat-tab>
      </mat-tab-group>
    </section>

    @if (tela.celular()) {
      <button matFab extended class="acao-flutuante" (click)="abrir({ modo: 'nova' })" [disabled]="!carregou()">
        <mat-icon>add</mat-icon> Adicionar tag
      </button>
    }
  `,
  styles: `
    .abas {
      --mat-tab-active-label-text-color: var(--sc-vinho);
      --mat-tab-active-focus-label-text-color: var(--sc-vinho);
      --mat-tab-active-hover-label-text-color: var(--sc-vinho);
      --mat-tab-active-indicator-color: var(--sc-vinho);
      --mat-tab-active-focus-indicator-color: var(--sc-vinho);
      --mat-tab-active-hover-indicator-color: var(--sc-vinho);
    }
    .aba {
      padding-top: 16px;
    }
    .contagem {
      display: inline-block;
      min-width: 1.5em;
      margin-left: 6px;
      padding: 0 6px;
      border-radius: 999px;
      font-weight: 600;
      font-variant-numeric: tabular-nums;
      background: var(--sc-neutro-fundo);
      color: var(--sc-neutro);
    }
    .contagem:empty {
      visibility: hidden;
    }
    .contagem.destaque {
      background: var(--sc-vinho);
      color: #fff;
    }
    .produto {
      margin-right: 8px;
      font-weight: 500;
    }
    .acoes {
      width: 112px;
      text-align: right;
      white-space: nowrap;
    }
    .explica {
      max-width: 68ch;
      margin: 0 0 16px;
      color: var(--sc-texto-2);
    }
    .pendentes {
      list-style: none;
      margin: 0;
      padding: 0;
      display: flex;
      flex-direction: column;
      gap: 12px;
    }
    .pendente {
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: space-between;
      gap: 12px 16px;
      padding: 16px;
      border-radius: 16px;
      background: var(--sc-rosa);
      color: var(--sc-vinho);
    }
    .pendente-texto {
      display: flex;
      flex-direction: column;
      gap: 4px;
      min-width: 0;
    }
    .epc {
      font-size: 0.9375rem;
      font-weight: 500;
    }
    .pendente .sutil {
      color: #6d2a31;
    }
    .pendente-acoes {
      display: flex;
      gap: 8px;
      margin-left: auto;
    }
    @media (max-width: 839px) {
      .pagina {
        padding-bottom: 96px;
      }
      .pendente-acoes {
        width: 100%;
        justify-content: flex-end;
      }
    }
  `,
})
export class Tags implements OnInit {
  private readonly servico = inject(TagsService);
  private readonly produtosServico = inject(ProdutosService);
  private readonly dialog = inject(MatDialog);
  private readonly aviso = inject(MatSnackBar);
  protected readonly tela = inject(Tela);

  protected readonly epcLegivel = epcLegivel;
  protected readonly porVez = POR_VEZ;
  protected readonly esqueletos = [1, 2, 3, 4, 5, 6];
  protected readonly colunas = ['produto', 'epc', 'criado_em', 'acoes'];
  protected readonly tabela = new MatTableDataSource<Tag>([]);
  private readonly tags = signal<Tag[]>([]);
  protected readonly desconhecidas = signal<TagDesconhecida[]>([]);
  protected readonly carregou = signal(false);
  protected readonly erro = signal('');
  protected readonly busca = signal('');
  protected readonly limite = signal(POR_VEZ);
  protected aba = 0;
  private produtos: Produto[] = [];

  protected readonly totalTags = computed(() => this.tags().length);
  protected readonly filtradas = computed(() => {
    const termo = normalizarBusca(this.busca());
    return this.tags().filter(
      (t) =>
        !termo || normalizarBusca(`${t.epc} ${t.produtos?.nome ?? ''} ${t.produtos?.sku ?? ''}`).includes(termo),
    );
  });
  protected readonly visiveis = computed(() => this.filtradas().slice(0, this.limite()));

  private readonly sort = viewChild(MatSort);
  private readonly paginator = viewChild(MatPaginator);

  constructor() {
    this.tabela.filterPredicate = (t, termo) =>
      normalizarBusca(`${t.epc} ${t.produtos?.nome ?? ''} ${t.produtos?.sku ?? ''}`).includes(termo);
    this.tabela.sortingDataAccessor = (t, coluna) =>
      coluna === 'produto' ? normalizarBusca(t.produtos?.nome ?? '') : String(t[coluna as keyof Tag]);
    effect(() => {
      this.tabela.sort = this.sort() ?? null;
      this.tabela.paginator = this.paginator() ?? null;
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected haQuanto(quando: string): string {
    return haQuantoTempo(new Date(quando));
  }

  protected async carregar(): Promise<void> {
    this.erro.set('');
    try {
      const [tags, desconhecidas, produtos] = await Promise.all([
        this.servico.listar(),
        this.servico.desconhecidas(),
        this.produtosServico.listar(),
      ]);
      this.tags.set(tags);
      this.tabela.data = tags;
      this.desconhecidas.set(desconhecidas);
      this.produtos = produtos;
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

  protected async abrir(d: Omit<DadosTagDialogo, 'produtos'>): Promise<void> {
    if (this.produtos.length === 0) {
      this.aviso.open('Cadastre um produto antes de cadastrar tags.', 'OK', { duration: 4000 });
      return;
    }
    const dados: DadosTagDialogo = { ...d, produtos: this.produtos };
    const ref = this.dialog.open(TagDialogo, opcoesDialogo(this.tela.celular(), dados, '560px'));
    if (await firstValueFrom(ref.afterClosed())) {
      const textos = { nova: 'Tag cadastrada.', trocar: 'Produto da tag trocado.', associar: 'Tag cadastrada.' };
      this.aviso.open(textos[d.modo], 'OK', { duration: 3000 });
      await this.carregar();
    }
  }

  protected async excluir(t: Tag): Promise<void> {
    const ok = await confirmar(this.dialog, {
      titulo: 'Excluir a tag?',
      texto: `A etiqueta ${epcLegivel(t.epc)} deixa de ser "${t.produtos?.nome ?? ''}". Se ela for lida de novo, aparece em "Lidas, sem produto".`,
      sim: 'Excluir',
      perigo: true,
    });
    if (!ok) return;
    await this.executar(() => this.servico.excluir(t.epc), 'Tag excluída.');
  }

  protected async descartar(t: TagDesconhecida): Promise<void> {
    await this.executar(() => this.servico.descartar(t.epc), 'Etiqueta tirada da lista.');
  }

  private async executar(acao: () => Promise<void>, sucesso: string): Promise<void> {
    try {
      await acao();
      this.aviso.open(sucesso, 'OK', { duration: 3000 });
    } catch (e) {
      this.aviso.open(mensagemDeErro(e), 'OK', { duration: 6000 });
    }
    await this.carregar();
  }
}
