import { DestroyRef, inject, Injectable, signal } from '@angular/core';

/** Largura a partir da qual o admin usa o layout de computador (menu lateral e tabelas). */
export const LARGURA_COMPUTADOR = 840;

/**
 * Tamanho da tela como signal. Lê o matchMedia já na criação: a primeira pintura sai no layout certo
 * (antes, o app desenhava o layout de computador e trocava logo depois, e a tela "pulava").
 */
@Injectable({ providedIn: 'root' })
export class Tela {
  private readonly consulta = window.matchMedia(`(max-width: ${LARGURA_COMPUTADOR - 1}px)`);
  readonly celular = signal(this.consulta.matches);

  constructor() {
    const ouvir = (e: MediaQueryListEvent) => this.celular.set(e.matches);
    this.consulta.addEventListener('change', ouvir);
    inject(DestroyRef).onDestroy(() => this.consulta.removeEventListener('change', ouvir));
  }
}
