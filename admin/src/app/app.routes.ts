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
        path: 'produtos',
        title: 'Produtos · SmartCart Admin',
        loadComponent: () => import('./paginas/produtos/produtos').then((m) => m.Produtos),
      },
      { path: '', pathMatch: 'full', redirectTo: 'produtos' },
    ],
  },
  { path: '**', redirectTo: '' },
];
