import { ChangeDetectionStrategy, Component, computed, inject, signal } from '@angular/core';
import { toSignal } from '@angular/core/rxjs-interop';
import {
  AbstractControl,
  FormControl,
  ReactiveFormsModule,
  ValidationErrors,
  Validators,
} from '@angular/forms';
import { MatAutocompleteModule } from '@angular/material/autocomplete';
import { MatButtonModule } from '@angular/material/button';
import { MAT_DIALOG_DATA, MatDialogModule, MatDialogRef } from '@angular/material/dialog';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatInputModule } from '@angular/material/input';
import { mensagemDeErro } from '../../core/erros';
import { epcLegivel, normalizarBusca, normalizarEpc, reais } from '../../core/formato';
import { Produto } from '../../core/tipos';
import { TagsService } from './tags.service';

/**
 * nova: digita o EPC e escolhe o produto.  trocar: muda o produto de uma tag cadastrada.
 * associar: tag lida por um carrinho (tags_desconhecidas) -> produto.
 */
export interface DadosTagDialogo {
  modo: 'nova' | 'trocar' | 'associar';
  epc?: string;
  produtoId?: number;
  produtos: Produto[];
}

function epcValido(c: AbstractControl<string>): ValidationErrors | null {
  return normalizarEpc(c.value) ? null : { epc: true };
}
function produtoEscolhido(c: AbstractControl<Produto | string | null>): ValidationErrors | null {
  return typeof c.value === 'object' && c.value !== null ? null : { produto: true };
}

const TITULOS = { nova: 'Adicionar tag', trocar: 'Trocar o produto da tag', associar: 'Cadastrar tag lida' };

/** Fecha com true se salvou. */
@Component({
  selector: 'app-tag-dialogo',
  imports: [
    ReactiveFormsModule,
    MatDialogModule,
    MatFormFieldModule,
    MatInputModule,
    MatAutocompleteModule,
    MatButtonModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <h2 mat-dialog-title>{{ titulo }}</h2>
    <form (ngSubmit)="salvar()">
      <mat-dialog-content class="form-coluna">
        @if (dados.modo === 'nova') {
          <mat-form-field appearance="outline" subscriptSizing="dynamic">
            <mat-label>EPC (24 caracteres hexadecimais)</mat-label>
            <input
              matInput
              [formControl]="epc"
              class="mono"
              placeholder="E2004717D9B06426E1820113"
              autocomplete="off"
              cdkFocusInitial
            />
            <mat-hint>Espaços e minúsculas são aceitos.</mat-hint>
            @if (epc.invalid) {
              <mat-error>O EPC precisa ter 24 caracteres de 0-9 e A-F.</mat-error>
            }
          </mat-form-field>
        } @else {
          <p class="epc">
            <span class="sutil">EPC</span><br />
            <span class="mono">{{ epcLegivel(dados.epc ?? '') }}</span>
          </p>
        }

        <mat-form-field appearance="outline" subscriptSizing="dynamic">
          <mat-label>Produto</mat-label>
          <input
            matInput
            [formControl]="produto"
            [matAutocomplete]="auto"
            placeholder="Digite o nome ou o SKU"
          />
          <mat-autocomplete
            #auto="matAutocomplete"
            [displayWith]="nomeDoProduto"
            autoActiveFirstOption
          >
            @for (p of opcoes(); track p.id) {
              <mat-option [value]="p">
                <span>{{ p.nome }}</span>
                <span class="sutil"> · {{ p.sku }} · {{ reais(p.preco) }}</span>
                @if (!p.ativo) {
                  <span class="sutil"> · inativo</span>
                }
              </mat-option>
            } @empty {
              <mat-option disabled>Nenhum produto encontrado.</mat-option>
            }
          </mat-autocomplete>
          @if (produto.invalid) {
            <mat-error>Escolha um produto da lista.</mat-error>
          }
        </mat-form-field>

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
    .epc {
      margin: 0 0 16px;
    }
    .erro {
      margin: 8px 0 0;
      color: var(--mat-sys-error);
    }
  `,
})
export class TagDialogo {
  protected readonly dados = inject<DadosTagDialogo>(MAT_DIALOG_DATA);
  private readonly ref = inject(MatDialogRef<TagDialogo, boolean>);
  private readonly servico = inject(TagsService);

  protected readonly titulo = TITULOS[this.dados.modo];
  protected readonly reais = reais;
  protected readonly epcLegivel = epcLegivel;

  protected readonly epc = new FormControl('', { nonNullable: true, validators: epcValido });
  protected readonly produto = new FormControl<Produto | string | null>(
    this.dados.produtos.find((p) => p.id === this.dados.produtoId) ?? null,
    [Validators.required, produtoEscolhido],
  );
  private readonly textoProduto = toSignal(this.produto.valueChanges, {
    initialValue: this.produto.value,
  });

  /** Produtos que batem com o que foi digitado (ativos primeiro), no máximo 50. */
  protected readonly opcoes = computed(() => {
    const v = this.textoProduto();
    const termo = typeof v === 'string' ? normalizarBusca(v) : '';
    return this.dados.produtos
      .filter((p) => !termo || normalizarBusca(`${p.nome} ${p.sku}`).includes(termo))
      .sort((a, b) => Number(b.ativo) - Number(a.ativo) || a.nome.localeCompare(b.nome, 'pt-BR'))
      .slice(0, 50);
  });

  protected readonly salvando = signal(false);
  protected readonly erro = signal('');

  protected nomeDoProduto(p: Produto | string | null): string {
    return typeof p === 'object' && p !== null ? `${p.nome} (${p.sku})` : (p ?? '');
  }

  protected async salvar(): Promise<void> {
    const precisaEpc = this.dados.modo === 'nova';
    if ((precisaEpc && this.epc.invalid) || this.produto.invalid) {
      this.epc.markAsTouched();
      this.produto.markAsTouched();
      return;
    }
    const produtoId = (this.produto.value as Produto).id;
    this.salvando.set(true);
    this.erro.set('');
    try {
      if (this.dados.modo === 'nova') {
        await this.servico.criar(normalizarEpc(this.epc.value)!, produtoId);
      } else if (this.dados.modo === 'trocar') {
        await this.servico.trocarProduto(this.dados.epc!, produtoId);
      } else {
        await this.servico.associar(this.dados.epc!, produtoId);
      }
      this.ref.close(true);
    } catch (e) {
      this.erro.set(mensagemDeErro(e));
      this.salvando.set(false);
    }
  }
}
