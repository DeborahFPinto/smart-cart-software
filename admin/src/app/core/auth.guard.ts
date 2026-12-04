import { inject } from '@angular/core';
import { CanActivateFn, Router } from '@angular/router';
import { AuthService } from './auth.service';

/** Só deixa entrar quem está logado; o resto vai para o login. */
export const authGuard: CanActivateFn = async () => {
  const auth = inject(AuthService);
  const router = inject(Router);
  await auth.pronto;
  return auth.logado() ? true : router.createUrlTree(['/login']);
};

/** Tela de login: quem já está logado vai direto para o app. */
export const semLoginGuard: CanActivateFn = async () => {
  const auth = inject(AuthService);
  const router = inject(Router);
  await auth.pronto;
  return auth.logado() ? router.createUrlTree(['/']) : true;
};
