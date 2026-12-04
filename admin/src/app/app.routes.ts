import { Routes } from '@angular/router';
import { authGuard, semLoginGuard } from './core/auth.guard';
import { Moldura } from './core/moldura';

// Cada página é carregada só quando abre (o app inicial fica leve no celular).
export const routes: Routes = [
  {
    path: 'login',
    title: 'Entrar · SmartCart Admin',
    canActivate: [semLoginGuard],
    loadComponent: () => import('./paginas/login/login').then((m) => m.Login),
  },
  {
    path: '',
    component: Moldura,
    canActivate: [authGuard],
    canActivateChild: [authGuard],
    children: [
      {
        path: 'painel',
        title: 'Painel · SmartCart Admin',
        loadComponent: () => import('./paginas/painel/painel').then((m) => m.Painel),
      },
      {
        path: 'produtos',
        title: 'Produtos · SmartCart Admin',
        loadComponent: () => import('./paginas/produtos/produtos').then((m) => m.Produtos),
      },
      {
        path: 'tags',
        title: 'Tags · SmartCart Admin',
        loadComponent: () => import('./paginas/tags/tags').then((m) => m.Tags),
      },
      {
        path: 'vendas',
        title: 'Vendas · SmartCart Admin',
        loadComponent: () => import('./paginas/vendas/vendas').then((m) => m.Vendas),
      },
      {
        path: 'carrinhos',
        title: 'Carrinhos · SmartCart Admin',
        loadComponent: () => import('./paginas/carrinhos/carrinhos').then((m) => m.Carrinhos),
      },
      { path: '', pathMatch: 'full', redirectTo: 'painel' },
    ],
  },
  { path: '**', redirectTo: '' },
];
