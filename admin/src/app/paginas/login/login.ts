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
    <main class="tela">
      <section class="marca" aria-label="Smart Cart">
        <p class="marca-nome" aria-hidden="true">Smart<br />Cart</p>
        <p class="marca-texto">Administração do carrinho inteligente: produtos, etiquetas RFID, vendas e carrinhos.</p>
      </section>

      <section class="lado-form">
        <form class="form" [formGroup]="form" (ngSubmit)="entrar()">
          <h1>Entrar</h1>
          <p class="sutil">Use a conta de administrador da loja.</p>

          <mat-form-field appearance="outline">
            <mat-label>E-mail</mat-label>
            <input matInput type="email" formControlName="email" autocomplete="username" inputmode="email" />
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
            <p class="dialogo-erro" role="alert">{{ erro() }}</p>
          }

          <button matButton="filled" type="submit" class="entrar" [disabled]="enviando()">
            @if (enviando()) {
              <mat-spinner diameter="20" />
            } @else {
              Entrar
            }
          </button>
        </form>
      </section>
    </main>
  `,
  styles: `
    .tela {
      display: grid;
      grid-template-columns: minmax(0, 1.1fr) minmax(360px, 1fr);
      min-height: 100dvh;
      background: var(--mat-sys-surface);
    }
    .marca {
      display: flex;
      flex-direction: column;
      justify-content: flex-end;
      padding: 48px 56px;
      background: var(--sc-vinho);
      color: var(--sc-rosa);
    }
    .marca-nome {
      margin: 0;
      font-family: var(--sc-cartaz);
      font-size: clamp(4.5rem, 11vw, 9rem);
      line-height: 0.92;
      letter-spacing: 0.005em;
      text-shadow: 4px 4px 0 var(--sc-vinho-escuro);
    }
    .marca-texto {
      max-width: 34ch;
      margin: 24px 0 0;
      font: var(--mat-sys-body-large);
      color: #f4c6cb;
    }
    .lado-form {
      display: grid;
      place-items: center;
      padding: 32px 24px;
    }
    .form {
      display: flex;
      flex-direction: column;
      gap: 4px;
      width: min(380px, 100%);
    }
    h1 {
      margin: 0;
      font-family: var(--sc-cartaz);
      font-weight: 400;
      font-size: 2.5rem;
      line-height: 1.1;
      color: var(--sc-vinho);
    }
    .sutil {
      margin: 4px 0 24px;
      font: var(--mat-sys-body-large);
    }
    .dialogo-erro {
      margin: 0 0 12px;
    }
    .entrar {
      height: 52px;
      margin-top: 8px;
      font-size: 1rem;
    }
    @media (max-width: 839px) {
      .tela {
        grid-template-columns: minmax(0, 1fr);
        grid-template-rows: auto 1fr;
      }
      .marca {
        padding: calc(32px + env(safe-area-inset-top)) 24px 28px;
      }
      .marca-nome {
        font-size: 4.5rem;
      }
      .marca-texto {
        margin-top: 12px;
        font: var(--mat-sys-body-medium);
      }
      .lado-form {
        place-items: start center;
        padding: 28px 24px 40px;
      }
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
