import { ChangeDetectionStrategy, Component, computed, inject, signal } from '@angular/core';
import { toSignal } from '@angular/core/rxjs-interop';
import {
  AbstractControl,
  NonNullableFormBuilder,
  ReactiveFormsModule,
  ValidationErrors,
  Validators,
} from '@angular/forms';
import { MatButtonModule } from '@angular/material/button';
import { MAT_DIALOG_DATA, MatDialogModule, MatDialogRef } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatInputModule } from '@angular/material/input';
import { MatSlideToggleModule } from '@angular/material/slide-toggle';
import { mensagemDeErro } from '../../core/erros';
import { campoParaCentavos, centavosParaCampo, reais } from '../../core/formato';
import { Preco } from '../../core/preco';
import { PRECO_MINIMO, precoAbaixoDoMinimo } from '../../core/regras';
import { Produto } from '../../core/tipos';
import { ProdutosService } from './produtos.service';

function precoValido(c: AbstractControl<string>): ValidationErrors | null {
  return campoParaCentavos(c.value) === null ? { preco: true } : null;
}

/** Criar (data = null) ou editar um produto. Fecha com true se salvou. */
@Component({
  selector: 'app-produto-dialogo',
  imports: [
    ReactiveFormsModule,
    MatDialogModule,
    MatFormFieldModule,
    MatInputModule,
    MatSlideToggleModule,
    MatButtonModule,
    Preco,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <h2 mat-dialog-title>{{ produto ? 'Editar produto' : 'Novo produto' }}</h2>
    <form [formGroup]="form" (ngSubmit)="salvar()">
      <mat-dialog-content class="form-coluna">
        <mat-form-field appearance="outline" subscriptSizing="dynamic">
          <mat-label>Nome</mat-label>
          <input matInput formControlName="nome" maxlength="30" />
          <mat-hint>Como aparece na tela do carrinho</mat-hint>
          <mat-hint align="end">{{ form.controls.nome.value.length }}/30</mat-hint>
          @if (form.controls.nome.hasError('required')) {
            <mat-error>Digite o nome.</mat-error>
          }
        </mat-form-field>

        <mat-form-field appearance="outline" subscriptSizing="dynamic">
          <mat-label>SKU (código interno)</mat-label>
          <input matInput formControlName="sku" placeholder="LEITE-1L" class="mono" />
          @if (form.controls.sku.hasError('required')) {
            <mat-error>Digite o SKU.</mat-error>
          }
        </mat-form-field>

        <div class="form-linha">
          <mat-form-field appearance="outline" subscriptSizing="dynamic">
            <mat-label>Preço</mat-label>
            <span matTextPrefix>R$&nbsp;</span>
            <input matInput formControlName="preco" inputmode="decimal" placeholder="0,00" />
            @if (form.controls.preco.invalid) {
              <mat-error>Ex.: 5,49</mat-error>
            }
          </mat-form-field>
          <mat-form-field appearance="outline" subscriptSizing="dynamic">
            <mat-label>Estoque</mat-label>
            <input matInput type="number" formControlName="estoque" step="1" />
            @if (form.controls.estoque.invalid) {
              <mat-error>Número inteiro.</mat-error>
            }
          </mat-form-field>
        </div>

        <div class="previa" aria-hidden="true">
          <span class="previa-nome">{{ form.controls.nome.value || 'Nome do produto' }}</span>
          @if (precoCentavos() !== null) {
            <app-preco [centavos]="precoCentavos()!" tamanho="m" />
          }
        </div>

        <mat-slide-toggle formControlName="ativo">
          À venda (desligado, some do catálogo dos carrinhos)
        </mat-slide-toggle>

        @if (erro()) {
          <p class="dialogo-erro" role="alert">{{ erro() }}</p>
        }
      </mat-dialog-content>
      <mat-dialog-actions align="end">
        <button matButton type="button" mat-dialog-close>Cancelar</button>
        <button matButton="filled" type="submit" [disabled]="salvando()">
          {{ salvando() ? 'Salvando…' : 'Salvar' }}
        </button>
      </mat-dialog-actions>
    </form>
  `,
  styles: `
    mat-slide-toggle {
      margin: 4px 0;
    }
    /* Prévia de como o preço aparece, no estilo de cartaz */
    .previa {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 12px;
      min-height: 64px;
      padding: 10px 16px;
      border-radius: 12px;
      background: var(--sc-rosa);
      color: var(--sc-vinho);
    }
    .previa-nome {
      min-width: 0;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
      font: var(--mat-sys-title-medium);
    }
  `,
})
export class ProdutoDialogo {
  protected readonly produto = inject<Produto | null>(MAT_DIALOG_DATA);
  private readonly ref = inject(MatDialogRef<ProdutoDialogo, boolean>);
  private readonly servico = inject(ProdutosService);

  protected readonly form = inject(NonNullableFormBuilder).group({
    nome: [this.produto?.nome ?? '', [Validators.required, Validators.maxLength(30)]],
    sku: [this.produto?.sku ?? '', Validators.required],
    preco: [this.produto ? centavosParaCampo(this.produto.preco) : '', precoValido],
    estoque: [this.produto?.estoque ?? 0, [Validators.required, Validators.pattern(/^-?\d+$/)]],
    ativo: [this.produto?.ativo ?? true],
  });
  private readonly precoDigitado = toSignal(this.form.controls.preco.valueChanges, {
    initialValue: this.form.controls.preco.value,
  });
  protected readonly precoCentavos = computed(() => campoParaCentavos(this.precoDigitado()));
  protected readonly salvando = signal(false);
  protected readonly erro = signal('');

  protected async salvar(): Promise<void> {
    if (this.form.invalid) {
      this.form.markAllAsTouched();
      return;
    }
    const v = this.form.getRawValue();
    const dados = {
      nome: v.nome.trim(),
      sku: v.sku.trim().toUpperCase(),
      preco: campoParaCentavos(v.preco)!,
      estoque: Number(v.estoque),
      ativo: v.ativo,
    };
    if (!dados.nome || !dados.sku) {
      this.erro.set('Nome e SKU não podem ficar em branco.');
      return;
    }
    if (precoAbaixoDoMinimo(dados.preco, dados.ativo)) {
      this.erro.set(
        `À venda, o preço mínimo é ${reais(PRECO_MINIMO)} (o PIX do Asaas não aceita menos). Aumente o preço ou desligue "À venda".`,
      );
      return;
    }
    this.salvando.set(true);
    this.erro.set('');
    try {
      if (this.produto) await this.servico.atualizar(this.produto.id, dados);
      else await this.servico.criar(dados);
      this.ref.close(true);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
      this.salvando.set(false);
    }
  }
}
