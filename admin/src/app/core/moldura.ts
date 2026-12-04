import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { MatButtonModule } from '@angular/material/button';
import { MatIconModule } from '@angular/material/icon';
import { MatTooltipModule } from '@angular/material/tooltip';
import { Router, RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';
import { AuthService } from './auth.service';
import { Tela } from './tela';

interface ItemMenu {
  rota: string;
  rotulo: string;
  icone: string;
}

/** Destinos do menu, na ordem em que aparecem. Página nova = rota em app.routes.ts + item aqui (+ ícone no index.html). */
export const MENU: ItemMenu[] = [
  { rota: '/painel', rotulo: 'Painel', icone: 'monitoring' },
  { rota: '/produtos', rotulo: 'Produtos', icone: 'inventory_2' },
  { rota: '/tags', rotulo: 'Tags', icone: 'sell' },
  { rota: '/vendas', rotulo: 'Vendas', icone: 'receipt_long' },
  { rota: '/carrinhos', rotulo: 'Carrinhos', icone: 'shopping_cart' },
];

/**
 * Moldura das páginas logadas: faixa vinho no topo (como o cabeçalho do site do grupo) e o menu.
 * Computador: menu lateral fixo. Celular: barra de navegação embaixo, ao alcance do polegar.
 * Quem rola é a própria página (não uma caixa interna), então a barra do navegador do celular se recolhe normalmente.
 */
@Component({
  selector: 'app-moldura',
  imports: [MatIconModule, MatButtonModule, MatTooltipModule, RouterOutlet, RouterLink, RouterLinkActive],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <header class="topo">
      <a routerLink="/painel" class="marca" aria-label="Smart Cart, ir para o painel">
        <span class="marca-nome">Smart Cart</span>
        <span class="marca-admin">admin</span>
      </a>
      <span class="espaco"></span>
      @if (!tela.celular()) {
        <span class="email">{{ auth.email() }}</span>
      }
      <button matIconButton class="sair" (click)="sair()" matTooltip="Sair" aria-label="Sair da conta">
        <mat-icon>logout</mat-icon>
      </button>
    </header>

    <div class="corpo">
      @if (!tela.celular()) {
        <nav class="lateral" aria-label="Menu principal">
          @for (item of menu; track item.rota) {
            <a [routerLink]="item.rota" routerLinkActive="ativo" ariaCurrentWhenActive="page" class="destino">
              <mat-icon>{{ item.icone }}</mat-icon>
              <span>{{ item.rotulo }}</span>
            </a>
          }
        </nav>
      }
      <main class="conteudo">
        <router-outlet />
      </main>
    </div>

    @if (tela.celular()) {
      <nav class="inferior" aria-label="Menu principal">
        @for (item of menu; track item.rota) {
          <a [routerLink]="item.rota" routerLinkActive="ativo" ariaCurrentWhenActive="page" class="aba">
            <span class="aba-icone"><mat-icon>{{ item.icone }}</mat-icon></span>
            <span class="aba-rotulo">{{ item.rotulo }}</span>
          </a>
        }
      </nav>
    }
  `,
  styles: `
    :host {
      display: block;
      min-height: 100dvh;
    }

    /* Faixa vinho do topo */
    .topo {
      position: sticky;
      top: 0;
      z-index: 10;
      display: flex;
      align-items: center;
      gap: 8px;
      height: calc(var(--sc-topo) + env(safe-area-inset-top));
      padding: env(safe-area-inset-top) 8px 0 20px;
      background: var(--sc-vinho);
      color: var(--sc-rosa);
    }
    .marca {
      display: flex;
      align-items: center;
      align-self: stretch;
      gap: 10px;
      color: inherit;
      text-decoration: none;
    }
    .marca-nome {
      font-family: var(--sc-cartaz);
      font-size: 1.625rem;
      line-height: 1;
      letter-spacing: 0.01em;
      text-shadow: 2px 2px 0 var(--sc-vinho-escuro);
    }
    .marca-admin {
      font: var(--mat-sys-label-large);
      font-weight: 500;
      letter-spacing: 0.08em;
      text-transform: uppercase;
      color: #f4b9bf;
    }
    .espaco {
      flex: 1;
    }
    .email {
      font: var(--mat-sys-body-medium);
      color: #f4c6cb;
      margin-right: 4px;
    }
    .sair {
      color: var(--sc-rosa);
    }

    /* Computador: menu lateral + conteúdo */
    .corpo {
      display: flex;
      align-items: flex-start;
    }
    .conteudo {
      flex: 1;
      min-width: 0;
    }
    .lateral {
      position: sticky;
      top: var(--sc-topo);
      flex: none;
      display: flex;
      flex-direction: column;
      gap: 4px;
      width: 224px;
      height: calc(100dvh - var(--sc-topo));
      padding: 16px 12px;
      border-right: 1px solid var(--sc-fio);
      background: var(--mat-sys-surface);
    }
    .destino {
      display: flex;
      align-items: center;
      gap: 14px;
      height: 48px;
      padding: 0 16px;
      border-radius: 24px;
      color: var(--sc-texto-2);
      text-decoration: none;
      font: var(--mat-sys-label-large);
      font-size: 0.9375rem;
      transition: background-color 150ms ease-out, color 150ms ease-out;
    }
    .destino:hover {
      background: var(--sc-rosa-claro);
      color: var(--sc-vinho);
    }
    .destino.ativo {
      background: var(--sc-rosa);
      color: var(--sc-vinho);
      font-weight: 600;
    }
    .destino.ativo mat-icon,
    .aba.ativo mat-icon {
      font-variation-settings: 'FILL' 1;
    }

    /* Celular: navegação inferior (padrão Material 3) */
    .inferior {
      position: fixed;
      left: 0;
      right: 0;
      bottom: 0;
      z-index: 10;
      display: grid;
      grid-template-columns: repeat(5, 1fr);
      height: calc(var(--sc-rodape-nav) + env(safe-area-inset-bottom));
      padding-bottom: env(safe-area-inset-bottom);
      background: var(--mat-sys-surface);
      border-top: 1px solid var(--sc-fio);
    }
    .aba {
      display: flex;
      flex-direction: column;
      align-items: center;
      justify-content: center;
      gap: 4px;
      min-width: 0;
      color: var(--sc-texto-2);
      text-decoration: none;
    }
    .aba-icone {
      display: grid;
      place-items: center;
      width: 56px;
      height: 30px;
      border-radius: 15px;
      transition: background-color 150ms ease-out;
    }
    .aba-rotulo {
      font: var(--mat-sys-label-medium);
      white-space: nowrap;
    }
    .aba.ativo {
      color: var(--sc-vinho);
    }
    .aba.ativo .aba-icone {
      background: var(--sc-rosa);
    }
    .aba.ativo .aba-rotulo {
      font-weight: 700;
    }
    @media (max-width: 839px) {
      .conteudo {
        padding-bottom: calc(var(--sc-rodape-nav) + env(safe-area-inset-bottom));
      }
      .topo {
        padding-left: 16px;
      }
    }
  `,
})
export class Moldura {
  protected readonly auth = inject(AuthService);
  protected readonly tela = inject(Tela);
  private readonly router = inject(Router);
  protected readonly menu = MENU;

  protected async sair(): Promise<void> {
    await this.auth.sair();
    await this.router.navigateByUrl('/login');
  }
}
