import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MAT_DIALOG_DATA, MatDialog, MatDialogModule } from '@angular/material/dialog';
import { firstValueFrom } from 'rxjs';

export interface Confirmacao {
  titulo: string;
  texto: string;
  sim: string;
  perigo?: boolean;
}

/** Diálogo "tem certeza?". Use a função confirmar() abaixo. */
@Component({
  selector: 'app-confirmar',
  imports: [MatDialogModule, MatButtonModule],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <h2 mat-dialog-title>{{ dados.titulo }}</h2>
    <mat-dialog-content>{{ dados.texto }}</mat-dialog-content>
    <mat-dialog-actions align="end">
      <button matButton mat-dialog-close>Cancelar</button>
      <button
        matButton="filled"
        [mat-dialog-close]="true"
        [class.perigo]="dados.perigo"
        cdkFocusInitial
      >
        {{ dados.sim }}
      </button>
    </mat-dialog-actions>
  `,
  styles: `
    .perigo {
      --mat-button-filled-container-color: var(--mat-sys-error);
      --mat-button-filled-label-text-color: var(--mat-sys-on-error);
    }
  `,
})
export class ConfirmarDialogo {
  protected readonly dados = inject<Confirmacao>(MAT_DIALOG_DATA);
}

/** Abre o diálogo e devolve true se o admin confirmou. */
export async function confirmar(dialog: MatDialog, dados: Confirmacao): Promise<boolean> {
  const ref = dialog.open(ConfirmarDialogo, { data: dados, width: '420px' });
  return (await firstValueFrom(ref.afterClosed())) === true;
}
