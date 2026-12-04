import { computed, inject, Injectable, signal } from '@angular/core';
import { AuthError, Session } from '@supabase/supabase-js';
import { SupabaseService } from './supabase.service';

/** Sessão do admin (Supabase Auth, e-mail e senha). O cadastro público fica desligado no Supabase. */
@Injectable({ providedIn: 'root' })
export class AuthService {
  private readonly db = inject(SupabaseService).db;

  /** Sessão atual (null = não logado). */
  readonly sessao = signal<Session | null>(null);
  readonly logado = computed(() => this.sessao() !== null);
  readonly email = computed(() => this.sessao()?.user.email ?? '');

  /** Resolve quando a sessão salva no navegador já foi lida (os guards esperam por isto). */
  readonly pronto: Promise<void>;

  constructor() {
    this.pronto = this.db.auth.getSession().then(({ data }) => this.sessao.set(data.session));
    this.db.auth.onAuthStateChange((_evento, sessao) => this.sessao.set(sessao));
  }

  /** Entra com e-mail e senha. Devolve null se deu certo, ou a mensagem de erro para mostrar. */
  async entrar(email: string, senha: string): Promise<string | null> {
    try {
      const { error } = await this.db.auth.signInWithPassword({ email: email.trim(), password: senha });
      return error ? mensagemDeLogin(error) : null;
    } catch {
      return 'Sem conexão com o servidor. Confira a internet e tente de novo.';
    }
  }

  async sair(): Promise<void> {
    await this.db.auth.signOut();
    this.sessao.set(null);
  }
}

function mensagemDeLogin(e: AuthError): string {
  switch (e.code) {
    case 'invalid_credentials':
      return 'E-mail ou senha incorretos.';
    case 'email_not_confirmed':
      return 'Este e-mail ainda não foi confirmado.';
    case 'over_request_rate_limit':
    case 'over_email_send_rate_limit':
      return 'Muitas tentativas. Espere um minuto e tente de novo.';
    case 'user_banned':
      return 'Este usuário está bloqueado.';
  }
  if (e.status === 0 || e.name === 'AuthRetryableFetchError') {
    return 'Sem conexão com o servidor. Confira a internet e tente de novo.';
  }
  return 'Não foi possível entrar: ' + e.message;
}
