import { BreakpointObserver } from '@angular/cdk/layout';
import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { toSignal } from '@angular/core/rxjs-interop';
import { MatButtonModule } from '@angular/material/button';
import { MatIconModule } from '@angular/material/icon';
import { MatListModule } from '@angular/material/list';
import { MatSidenavModule } from '@angular/material/sidenav';
import { MatToolbarModule } from '@angular/material/toolbar';
import { MatTooltipModule } from '@angular/material/tooltip';
import { Router, RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';
import { map } from 'rxjs';
import { AuthService } from './auth.service';

interface ItemMenu {
  rota: string;
  rotulo: string;
  icone: string;
}

/** Itens do menu lateral, na ordem em que aparecem. Página nova = rota em app.routes.ts + item aqui. */
export const MENU: ItemMenu[] = [
  { rota: '/painel', rotulo: 'Painel', icone: 'monitoring' },
  { rota: '/produtos', rotulo: 'Produtos', icone: 'inventory_2' },
  { rota: '/tags', rotulo: 'Tags', icone: 'sell' },
  { rota: '/vendas', rotulo: 'Vendas', icone: 'receipt_long' },
  { rota: '/carrinhos', rotulo: 'Carrinhos', icone: 'shopping_cart' },
];

/** Moldura das páginas logadas: barra superior + menu lateral (gaveta no celular). */
@Component({
  selector: 'app-moldura',
  imports: [
    MatSidenavModule,
    MatToolbarModule,
    MatListModule,
    MatIconModule,
    MatButtonModule,
    MatTooltipModule,
    RouterOutlet,
    RouterLink,
    RouterLinkActive,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <mat-toolbar class="barra">
      @if (celular()) {
        <button matIconButton (click)="gaveta.toggle()" aria-label="Abrir o menu">
          <mat-icon>menu</mat-icon>
        </button>
      }
      <a routerLink="/" class="marca">
        <span class="logo" aria-hidden="true"><mat-icon>shopping_cart</mat-icon></span>
        <span>SmartCart <span class="marca-sub">Admin</span></span>
      </a>
      <span class="espaco"></span>
      <span class="email" [class.escondido]="celular()">{{ auth.email() }}</span>
      <button matIconButton (click)="sair()" matTooltip="Sair" aria-label="Sair">
        <mat-icon>logout</mat-icon>
      </button>
    </mat-toolbar>

    <mat-sidenav-container class="corpo">
      <mat-sidenav
        #gaveta
        [mode]="celular() ? 'over' : 'side'"
        [opened]="!celular()"
        [fixedInViewport]="celular()"
        fixedTopGap="64"
        class="menu"
      >
        <mat-nav-list>
          @for (item of menu; track item.rota) {
            <a
              mat-list-item
              [routerLink]="item.rota"
              routerLinkActive
              #ativo="routerLinkActive"
              [activated]="ativo.isActive"
              (click)="celular() && gaveta.close()"
            >
              <mat-icon matListItemIcon>{{ item.icone }}</mat-icon>
              <span matListItemTitle>{{ item.rotulo }}</span>
            </a>
          }
        </mat-nav-list>
        @if (celular()) {
          <p class="menu-email">{{ auth.email() }}</p>
        }
      </mat-sidenav>
      <mat-sidenav-content>
        <router-outlet />
      </mat-sidenav-content>
    </mat-sidenav-container>
  `,
  styles: `
    :host {
      display: flex;
      flex-direction: column;
      height: 100dvh;
    }
    .barra {
      position: relative;
      z-index: 2;
      height: 64px;
      gap: 8px;
      background: var(--mat-sys-surface);
      border-bottom: 1px solid var(--mat-sys-outline-variant);
    }
    .marca {
      display: flex;
      align-items: center;
      gap: 10px;
      color: inherit;
      text-decoration: none;
      font: var(--mat-sys-title-large);
      font-weight: 700;
    }
    .marca-sub {
      font-weight: 400;
      color: var(--mat-sys-on-surface-variant);
    }
    .logo {
      display: grid;
      place-items: center;
      width: 36px;
      height: 36px;
      border-radius: 10px;
      background: var(--mat-sys-primary);
      color: var(--mat-sys-on-primary);
    }
    .espaco {
      flex: 1;
    }
    .email {
      font: var(--mat-sys-body-medium);
      color: var(--mat-sys-on-surface-variant);
    }
    .escondido {
      display: none;
    }
    .corpo {
      flex: 1;
      background: transparent;
    }
    .menu {
      width: 232px;
      border-right: 1px solid var(--mat-sys-outline-variant);
      border-radius: 0;
      background: var(--mat-sys-surface);
    }
    mat-nav-list {
      padding: 12px 8px;
    }
    .menu-email {
      padding: 0 24px;
      color: var(--mat-sys-on-surface-variant);
      font: var(--mat-sys-body-small);
      word-break: break-all;
    }
  `,
})
export class Moldura {
  protected readonly auth = inject(AuthService);
  private readonly router = inject(Router);
  protected readonly menu = MENU;

  /** Tela estreita: menu vira gaveta que abre pelo botão. */
  protected readonly celular = toSignal(
    inject(BreakpointObserver)
      .observe('(max-width: 799px)')
      .pipe(map((r) => r.matches)),
    { initialValue: false },
  );

  protected async sair(): Promise<void> {
    await this.auth.sair();
    await this.router.navigateByUrl('/login');
  }
}
