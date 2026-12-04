import { MatDialogConfig } from '@angular/material/dialog';

/** Configuração dos diálogos de edição: janela no computador, tela cheia no celular. */
export function opcoesDialogo<D>(celular: boolean, dados: D, largura = '520px'): MatDialogConfig<D> {
  return celular
    ? { data: dados, width: '100vw', height: '100dvh', maxWidth: '100vw', panelClass: 'dialogo-cheio', autoFocus: false }
    : { data: dados, width: largura, maxWidth: '95vw', autoFocus: false };
}
