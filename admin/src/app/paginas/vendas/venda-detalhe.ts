import { DatePipe } from '@angular/common';
import { ChangeDetectionStrategy, Component, inject, OnInit, signal } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MAT_DIALOG_DATA, MatDialogModule } from '@angular/material/dialog';
import { mensagemDeErro } from '../../core/erros';
import { reais } from '../../core/formato';
import { Preco } from '../../core/preco';
import { STATUS_VENDA } from '../../core/regras';
import { Venda, VendaItem } from '../../core/tipos';
import { VendasService } from './vendas.service';

/** Detalhe de uma venda, como um cupom: itens, quantidades, preços da época e o total. */
@Component({
  selector: 'app-venda-detalhe',
  imports: [DatePipe, MatDialogModule, MatButtonModule, Preco],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <h2 mat-dialog-title>Venda de {{ venda.criado_em | date: "dd/MM 'às' HH:mm" }}</h2>
    <mat-dialog-content>
      <div class="cabecalho">
        <span class="selo" [class]="status.classe">{{ status.rotulo }}</span>
        <span class="sutil">{{ venda.carrinho_id }}</span>
      </div>

      <ul class="itens" aria-label="Itens da venda">
        @if (carregando()) {
          @for (i of [1, 2, 3]; track i) {
            <li class="linha">
              <span class="texto">
                <span class="esqueleto" style="width: 60%; height: 16px"></span>
                <span class="esqueleto" style="width: 35%; height: 12px"></span>
              </span>
            </li>
          }
        } @else if (erro()) {
          <li class="falha">{{ erro() }}</li>
        } @else {
          @for (i of itens(); track i.produto_id) {
            <li class="linha">
              <span class="texto">
                <span class="nome">{{ i.produtos?.nome ?? 'Produto #' + i.produto_id }}</span>
                <span class="sutil">{{ i.qtd }} × {{ reais(i.preco_unit) }}</span>
              </span>
              <span class="subtotal">{{ reais(i.qtd * i.preco_unit) }}</span>
            </li>
          } @empty {
            <li class="vazio">Venda sem itens.</li>
          }
        }
      </ul>

      <div class="total">
        <span>Total</span>
        <app-preco [centavos]="venda.total" tamanho="m" />
      </div>

      <dl class="info">
        @if (venda.pago_em) {
          <dt>Pago em</dt>
          <dd>{{ venda.pago_em | date: 'dd/MM/yyyy HH:mm:ss' }}</dd>
        }
        @if (venda.asaas_payment_id) {
          <dt>Cobrança Asaas</dt>
          <dd class="mono">{{ venda.asaas_payment_id }}</dd>
        }
        <dt>Código</dt>
        <dd class="mono">{{ venda.id }}</dd>
      </dl>
    </mat-dialog-content>
    <mat-dialog-actions align="end">
      <button matButton="tonal" mat-dialog-close>Fechar</button>
    </mat-dialog-actions>
  `,
  styles: `
    .cabecalho {
      display: flex;
      align-items: center;
      gap: 10px;
      margin-bottom: 12px;
    }
    .itens {
      list-style: none;
      margin: 0;
      padding: 0;
      border-top: 1px dashed var(--sc-fio);
    }
    .linha {
      display: flex;
      align-items: center;
      gap: 12px;
      min-height: 60px;
      padding: 10px 0;
      border-bottom: 1px dashed var(--sc-fio);
    }
    .texto {
      flex: 1;
      min-width: 0;
      display: flex;
      flex-direction: column;
      gap: 4px;
    }
    .nome {
      font: var(--mat-sys-body-large);
      color: var(--mat-sys-on-surface);
    }
    .subtotal {
      flex: none;
      font: var(--mat-sys-body-large);
      font-weight: 600;
      font-variant-numeric: tabular-nums;
      white-space: nowrap;
      color: var(--mat-sys-on-surface);
    }
    .total {
      display: flex;
      align-items: center;
      justify-content: space-between;
      margin: 12px 0 20px;
      padding: 12px 16px;
      border-radius: 12px;
      background: var(--sc-rosa);
      color: var(--sc-vinho);
      font: var(--mat-sys-title-medium);
      font-weight: 600;
    }
    .info {
      display: grid;
      grid-template-columns: max-content 1fr;
      gap: 6px 16px;
      margin: 0;
      font: var(--mat-sys-body-medium);
    }
    .info dt {
      color: var(--sc-texto-2);
    }
    .info dd {
      margin: 0;
      word-break: break-all;
      color: var(--mat-sys-on-surface);
    }
    .vazio {
      padding: 16px 0;
    }
  `,
})
export class VendaDetalhe implements OnInit {
  protected readonly venda = inject<Venda>(MAT_DIALOG_DATA);
  private readonly servico = inject(VendasService);
  protected readonly status = STATUS_VENDA[this.venda.status];
  protected readonly reais = reais;
  protected readonly itens = signal<VendaItem[]>([]);
  protected readonly carregando = signal(true);
  protected readonly erro = signal('');

  async ngOnInit(): Promise<void> {
    try {
      this.itens.set(await this.servico.itens(this.venda.id));
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
    } finally {
      this.carregando.set(false);
    }
  }
}
