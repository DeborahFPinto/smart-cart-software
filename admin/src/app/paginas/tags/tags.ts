import { DatePipe } from '@angular/common';
import {
  ChangeDetectionStrategy,
  Component,
  effect,
  inject,
  OnInit,
  signal,
  viewChild,
} from '@angular/core';
import { MatBadgeModule } from '@angular/material/badge';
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
import { MatTabsModule } from '@angular/material/tabs';
import { MatTooltipModule } from '@angular/material/tooltip';
import { firstValueFrom } from 'rxjs';
import { confirmar } from '../../core/confirmar';
import { mensagemDeErro } from '../../core/erros';
import { epcLegivel, haQuantoTempo, normalizarBusca } from '../../core/formato';
import { Produto, Tag, TagDesconhecida } from '../../core/tipos';
import { ProdutosService } from '../produtos/produtos.service';
import { DadosTagDialogo, TagDialogo } from './tag-dialogo';
import { TagsService } from './tags.service';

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
    MatProgressBarModule,
    MatTooltipModule,
    MatBadgeModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <section class="pagina">
      <div class="pagina-topo">
        <h1>Tags</h1>
        <button matButton (click)="carregar()" [disabled]="carregando()">
          <mat-icon>refresh</mat-icon> Atualizar
        </button>
        <button matButton="filled" (click)="abrir({ modo: 'nova' })" [disabled]="carregando()">
          <mat-icon>add</mat-icon> Adicionar tag
        </button>
      </div>
      <p class="pagina-sub">
        Cada etiqueta RFID (EPC) aponta para um produto. Várias tags do mesmo produto viram uma linha
        com quantidade no carrinho.
      </p>

      @if (erro()) {
        <div class="falha" role="alert">
          <span>{{ erro() }}</span>
          <button matButton (click)="carregar()">Tentar de novo</button>
        </div>
      }

      <mat-tab-group [(selectedIndex)]="aba" animationDuration="150ms" mat-stretch-tabs="false">
        <mat-tab>
          <ng-template mat-tab-label>Cadastradas ({{ totalTags() }})</ng-template>
          <div class="aba">
            <mat-form-field appearance="outline" class="busca" subscriptSizing="dynamic">
              <mat-icon matPrefix>search</mat-icon>
              <input
                matInput
                placeholder="Buscar por EPC, produto ou SKU"
                (input)="buscar($any($event.target).value)"
                aria-label="Buscar tag"
              />
            </mat-form-field>
            <div class="tabela-caixa">
              @if (carregando()) {
                <mat-progress-bar mode="indeterminate" />
              }
              <table mat-table [dataSource]="tabela" matSort>
                <ng-container matColumnDef="epc">
                  <th mat-header-cell *matHeaderCellDef mat-sort-header>EPC</th>
                  <td mat-cell *matCellDef="let t" class="mono">{{ epcLegivel(t.epc) }}</td>
                </ng-container>
                <ng-container matColumnDef="produto">
                  <th mat-header-cell *matHeaderCellDef mat-sort-header>Produto</th>
                  <td mat-cell *matCellDef="let t">
                    {{ t.produtos?.nome }}
                    <span class="sutil mono">{{ t.produtos?.sku }}</span>
                  </td>
                </ng-container>
                <ng-container matColumnDef="criado_em">
                  <th mat-header-cell *matHeaderCellDef mat-sort-header>Cadastrada em</th>
                  <td mat-cell *matCellDef="let t">{{ t.criado_em | date: 'dd/MM/yyyy HH:mm' }}</td>
                </ng-container>
                <ng-container matColumnDef="acoes">
                  <th mat-header-cell *matHeaderCellDef></th>
                  <td mat-cell *matCellDef="let t" class="acoes">
                    <button
                      matIconButton
                      (click)="abrir({ modo: 'trocar', epc: t.epc, produtoId: t.produto_id })"
                      matTooltip="Trocar o produto"
                      aria-label="Trocar o produto"
                    >
                      <mat-icon>swap_horiz</mat-icon>
                    </button>
                    <button
                      matIconButton
                      (click)="excluir(t)"
                      matTooltip="Excluir"
                      aria-label="Excluir a tag"
                    >
                      <mat-icon>delete</mat-icon>
                    </button>
                  </td>
                </ng-container>
                <tr mat-header-row *matHeaderRowDef="colunas"></tr>
                <tr mat-row *matRowDef="let t; columns: colunas"></tr>
                <tr class="mat-row" *matNoDataRow>
                  <td class="tabela-vazia" [attr.colspan]="colunas.length">
                    @if (carregando()) {
                      Carregando…
                    } @else if (busca()) {
                      Nenhuma tag encontrada para "{{ busca() }}".
                    } @else {
                      Nenhuma tag cadastrada ainda.
                    }
                  </td>
                </tr>
              </table>
              <mat-paginator [pageSizeOptions]="[25, 50, 100]" pageSize="25" showFirstLastButtons />
            </div>
          </div>
        </mat-tab>

        <mat-tab>
          <ng-template mat-tab-label>
            <span
              [matBadge]="desconhecidas().length"
              [matBadgeHidden]="desconhecidas().length === 0"
              matBadgeOverlap="false"
              matBadgeColor="warn"
              >Lidas e não cadastradas</span
            >
          </ng-template>
          <div class="aba">
            <p class="sutil explica">
              Para cadastrar uma etiqueta nova sem cabo USB: passe-a perto de um carrinho ligado. Em até
              5 min ela aparece aqui; escolha o produto e salve. O carrinho a reconhece na sincronização
              seguinte.
            </p>
            <div class="tabela-caixa">
              <table mat-table [dataSource]="desconhecidas()">
                <ng-container matColumnDef="epc">
                  <th mat-header-cell *matHeaderCellDef>EPC</th>
                  <td mat-cell *matCellDef="let t" class="mono">{{ epcLegivel(t.epc) }}</td>
                </ng-container>
                <ng-container matColumnDef="carrinho">
                  <th mat-header-cell *matHeaderCellDef>Lida por</th>
                  <td mat-cell *matCellDef="let t">{{ t.carrinho_id ?? '—' }}</td>
                </ng-container>
                <ng-container matColumnDef="visto_em">
                  <th mat-header-cell *matHeaderCellDef>Vista</th>
                  <td mat-cell *matCellDef="let t" [title]="t.visto_em | date: 'dd/MM/yyyy HH:mm'">
                    {{ haQuanto(t.visto_em) }}
                  </td>
                </ng-container>
                <ng-container matColumnDef="acoes">
                  <th mat-header-cell *matHeaderCellDef></th>
                  <td mat-cell *matCellDef="let t" class="acoes-largas">
                    <button matButton (click)="descartar(t)">Descartar</button>
                    <button matButton="tonal" (click)="abrir({ modo: 'associar', epc: t.epc })">
                      Escolher produto
                    </button>
                  </td>
                </ng-container>
                <tr mat-header-row *matHeaderRowDef="colunasDesc"></tr>
                <tr mat-row *matRowDef="let t; columns: colunasDesc"></tr>
                <tr class="mat-row" *matNoDataRow>
                  <td class="tabela-vazia" [attr.colspan]="colunasDesc.length">
                    {{ carregando() ? 'Carregando…' : 'Nenhuma tag esperando cadastro.' }}
                  </td>
                </tr>
              </table>
            </div>
          </div>
        </mat-tab>
      </mat-tab-group>
    </section>
  `,
  styles: `
    .aba {
      padding-top: 16px;
    }
    .busca {
      width: min(360px, 100%);
      margin-bottom: 12px;
    }
    .explica {
      margin: 0 0 12px;
      max-width: 72ch;
    }
    .acoes {
      width: 104px;
      text-align: right;
      white-space: nowrap;
    }
    .acoes-largas {
      text-align: right;
      white-space: nowrap;
    }
    .mono.sutil {
      margin-left: 6px;
    }
  `,
})
export class Tags implements OnInit {
  private readonly servico = inject(TagsService);
  private readonly produtosServico = inject(ProdutosService);
  private readonly dialog = inject(MatDialog);
  private readonly aviso = inject(MatSnackBar);

  protected readonly epcLegivel = epcLegivel;
  protected readonly colunas = ['epc', 'produto', 'criado_em', 'acoes'];
  protected readonly colunasDesc = ['epc', 'carrinho', 'visto_em', 'acoes'];
  protected readonly tabela = new MatTableDataSource<Tag>([]);
  protected readonly desconhecidas = signal<TagDesconhecida[]>([]);
  protected readonly totalTags = signal(0);
  protected readonly carregando = signal(true);
  protected readonly erro = signal('');
  protected readonly busca = signal('');
  protected aba = 0;
  private produtos: Produto[] = [];

  private readonly sort = viewChild.required(MatSort);
  private readonly paginator = viewChild.required(MatPaginator);

  constructor() {
    this.tabela.filterPredicate = (t, termo) =>
      normalizarBusca(`${t.epc} ${t.produtos?.nome ?? ''} ${t.produtos?.sku ?? ''}`).includes(termo);
    this.tabela.sortingDataAccessor = (t, coluna) =>
      coluna === 'produto' ? normalizarBusca(t.produtos?.nome ?? '') : String(t[coluna as keyof Tag]);
    effect(() => {
      this.tabela.sort = this.sort();
      this.tabela.paginator = this.paginator();
    });
  }

  ngOnInit(): void {
    void this.carregar();
  }

  protected haQuanto(quando: string): string {
    return haQuantoTempo(new Date(quando));
  }

  protected async carregar(): Promise<void> {
    this.carregando.set(true);
    this.erro.set('');
    try {
      const [tags, desconhecidas, produtos] = await Promise.all([
        this.servico.listar(),
        this.servico.desconhecidas(),
        this.produtosServico.listar(),
      ]);
      this.tabela.data = tags;
      this.totalTags.set(tags.length);
      this.desconhecidas.set(desconhecidas);
      this.produtos = produtos;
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

  protected async abrir(d: Omit<DadosTagDialogo, 'produtos'>): Promise<void> {
    if (this.produtos.length === 0) {
      this.aviso.open('Cadastre um produto antes de cadastrar tags.', 'OK', { duration: 4000 });
      return;
    }
    const ref = this.dialog.open(TagDialogo, {
      data: { ...d, produtos: this.produtos } satisfies DadosTagDialogo,
      width: '560px',
      autoFocus: false,
    });
    if (await firstValueFrom(ref.afterClosed())) {
      const textos = { nova: 'Tag cadastrada.', trocar: 'Produto da tag trocado.', associar: 'Tag cadastrada.' };
      this.aviso.open(textos[d.modo], 'OK', { duration: 3000 });
      await this.carregar();
    }
  }

  protected async excluir(t: Tag): Promise<void> {
    const ok = await confirmar(this.dialog, {
      titulo: 'Excluir a tag?',
      texto: `A etiqueta ${epcLegivel(t.epc)} deixa de ser "${t.produtos?.nome ?? ''}". Se ela for lida de novo, aparece como não cadastrada.`,
      sim: 'Excluir',
      perigo: true,
    });
    if (!ok) return;
    await this.executar(() => this.servico.excluir(t.epc), 'Tag excluída.');
  }

  protected async descartar(t: TagDesconhecida): Promise<void> {
    await this.executar(() => this.servico.descartar(t.epc), 'Tag descartada da lista.');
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
