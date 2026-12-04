import { ChangeDetectionStrategy, Component, inject, signal } from '@angular/core';
import { NonNullableFormBuilder, ReactiveFormsModule, Validators } from '@angular/forms';
import { MatButtonModule } from '@angular/material/button';
import { MatFormFieldModule } from '@angular/material/form-field';
import { MatIconModule } from '@angular/material/icon';
import { MatInputModule } from '@angular/material/input';
import { MatProgressSpinnerModule } from '@angular/material/progress-spinner';
import { Router } from '@angular/router';
import { AuthService } from '../../core/auth.service';

/** Login do admin (e-mail e senha). As contas são criadas à mão no painel do Supabase. */
@Component({
  selector: 'app-login',
  imports: [
    ReactiveFormsModule,
    MatFormFieldModule,
    MatInputModule,
    MatButtonModule,
    MatIconModule,
    MatProgressSpinnerModule,
  ],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <main class="fundo">
      <form class="cartao" [formGroup]="form" (ngSubmit)="entrar()">
        <div class="logo" aria-hidden="true"><mat-icon>shopping_cart</mat-icon></div>
        <h1>SmartCart Admin</h1>
        <p class="sutil">Entre com a conta de administrador da loja.</p>

        <mat-form-field appearance="outline">
          <mat-label>E-mail</mat-label>
          <input matInput type="email" formControlName="email" autocomplete="username" />
          @if (form.controls.email.hasError('email')) {
            <mat-error>Digite um e-mail válido.</mat-error>
          } @else if (form.controls.email.hasError('required')) {
            <mat-error>Digite o e-mail.</mat-error>
          }
        </mat-form-field>

        <mat-form-field appearance="outline">
          <mat-label>Senha</mat-label>
          <input
            matInput
            [type]="verSenha() ? 'text' : 'password'"
            formControlName="senha"
            autocomplete="current-password"
          />
          <button
            matIconButton
            matSuffix
            type="button"
            (click)="verSenha.set(!verSenha())"
            [attr.aria-label]="verSenha() ? 'Esconder a senha' : 'Mostrar a senha'"
          >
            <mat-icon>{{ verSenha() ? 'visibility_off' : 'visibility' }}</mat-icon>
          </button>
          @if (form.controls.senha.hasError('required')) {
            <mat-error>Digite a senha.</mat-error>
          }
        </mat-form-field>

        @if (erro()) {
          <p class="erro" role="alert">{{ erro() }}</p>
        }

        <button matButton="filled" type="submit" class="entrar" [disabled]="enviando()">
          @if (enviando()) {
            <mat-spinner diameter="20" />
          } @else {
            Entrar
          }
        </button>
      </form>
    </main>
  `,
  styles: `
    .fundo {
      min-height: 100dvh;
      display: grid;
      place-items: center;
      padding: 16px;
      background: var(--mat-sys-surface-container);
    }
    .cartao {
      width: min(400px, 100%);
      display: flex;
      flex-direction: column;
      gap: 4px;
      padding: 32px 28px 28px;
      border-radius: 20px;
      background: var(--mat-sys-surface);
      box-shadow: var(--mat-sys-level1);
    }
    .logo {
      display: grid;
      place-items: center;
      width: 48px;
      height: 48px;
      border-radius: 14px;
      background: var(--mat-sys-primary);
      color: var(--mat-sys-on-primary);
    }
    h1 {
      font: var(--mat-sys-headline-small);
      margin: 16px 0 0;
    }
    .sutil {
      margin: 4px 0 20px;
    }
    .erro {
      margin: 0 0 12px;
      padding: 10px 12px;
      border-radius: 8px;
      background: var(--mat-sys-error-container);
      color: var(--mat-sys-on-error-container);
      font: var(--mat-sys-body-medium);
    }
    .entrar {
      height: 48px;
      margin-top: 4px;
    }
  `,
})
export class Login {
  private readonly auth = inject(AuthService);
  private readonly router = inject(Router);

  protected readonly form = inject(NonNullableFormBuilder).group({
    email: ['', [Validators.required, Validators.email]],
    senha: ['', Validators.required],
  });
  protected readonly enviando = signal(false);
  protected readonly erro = signal('');
  protected readonly verSenha = signal(false);

  protected async entrar(): Promise<void> {
    if (this.form.invalid) {
      this.form.markAllAsTouched();
      return;
    }
    this.enviando.set(true);
    this.erro.set('');
    const { email, senha } = this.form.getRawValue();
    const falha = await this.auth.entrar(email, senha);
    this.enviando.set(false);
    if (falha) {
      this.erro.set(falha);
      return;
    }
    await this.router.navigateByUrl('/');
  }
}
