import { DatePipe } from '@angular/common';
import { ChangeDetectionStrategy, Component, inject, OnInit, signal } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MAT_DIALOG_DATA, MatDialogModule } from '@angular/material/dialog';
import { MatProgressBarModule } from '@angular/material/progress-bar';
import { mensagemDeErro } from '../../core/erros';
import { reais } from '../../core/formato';
import { STATUS_VENDA } from '../../core/regras';
import { Venda, VendaItem } from '../../core/tipos';
import { VendasService } from './vendas.service';

/** Detalhe de uma venda: itens, quantidades e preços da época. */
@Component({
  selector: 'app-venda-detalhe',
  imports: [DatePipe, MatDialogModule, MatButtonModule, MatProgressBarModule],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <h2 mat-dialog-title>
      Venda de {{ venda.criado_em | date: "dd/MM/yyyy 'às' HH:mm" }}
      <span class="selo" [class]="status.classe">{{ status.rotulo }}</span>
    </h2>
    <mat-dialog-content>
      <dl class="info">
        <dt>Carrinho</dt>
        <dd>{{ venda.carrinho_id }}</dd>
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

      @if (carregando()) {
        <mat-progress-bar mode="indeterminate" />
      } @else if (erro()) {
        <p class="falha">{{ erro() }}</p>
      } @else {
        <table class="itens">
          <thead>
            <tr>
              <th>Produto</th>
              <th class="num">Qtd</th>
              <th class="num">Preço</th>
              <th class="num">Subtotal</th>
            </tr>
          </thead>
          <tbody>
            @for (i of itens(); track i.produto_id) {
              <tr>
                <td>
                  {{ i.produtos?.nome ?? 'Produto #' + i.produto_id }}
                  <span class="sutil mono">{{ i.produtos?.sku }}</span>
                </td>
                <td class="num">{{ i.qtd }}</td>
                <td class="num">{{ reais(i.preco_unit) }}</td>
                <td class="num">{{ reais(i.qtd * i.preco_unit) }}</td>
              </tr>
            } @empty {
              <tr>
                <td colspan="4" class="sutil">Venda sem itens.</td>
              </tr>
            }
          </tbody>
          <tfoot>
            <tr>
              <td colspan="3">Total</td>
              <td class="num">{{ reais(venda.total) }}</td>
            </tr>
          </tfoot>
        </table>
      }
    </mat-dialog-content>
    <mat-dialog-actions align="end">
      <button matButton mat-dialog-close>Fechar</button>
    </mat-dialog-actions>
  `,
  styles: `
    h2 .selo {
      margin-left: 8px;
      vertical-align: middle;
    }
    .info {
      display: grid;
      grid-template-columns: max-content 1fr;
      gap: 4px 16px;
      margin: 0 0 16px;
    }
    .info dt {
      color: var(--mat-sys-on-surface-variant);
    }
    .info dd {
      margin: 0;
      word-break: break-all;
    }
    .itens {
      width: 100%;
      border-collapse: collapse;
    }
    .itens th,
    .itens td {
      padding: 8px 6px;
      border-bottom: 1px solid var(--mat-sys-outline-variant);
      text-align: left;
    }
    .itens th {
      font: var(--mat-sys-label-medium);
      color: var(--mat-sys-on-surface-variant);
    }
    .itens tfoot td {
      font-weight: 700;
      border-bottom: none;
    }
    .mono.sutil {
      margin-left: 6px;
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
