# SmartCart Admin (PWA em Angular)

App web do administrador da loja (RF05): login, produtos, tags, vendas, carrinhos e painel de métricas.
Instalável no celular (PWA). Fala **só com o Supabase** (tabelas, com login); quem protege os dados é o RLS do banco.

Angular 22 (componentes standalone, *signals*, OnPush) + Angular Material + `@supabase/supabase-js` + `@angular/pwa`.
Plano: fases 9 a 11 do [`docs/PLANO_IMPLEMENTACAO.md`](../docs/PLANO_IMPLEMENTACAO.md).

## Rodar no PC
Precisa do Node 22.22+ (ou 24).
```bash
cd admin
npm ci                 # 1ª vez (ou depois de mudar o package.json)
npx ng serve           # abre em http://localhost:4200 (recarrega sozinho ao salvar)
npx ng test --watch=false   # testes (Vitest)
npx ng build           # versão de produção em dist/admin/browser (com o service worker do PWA)
```
O login usa as contas de admin criadas à mão no Supabase (*Authentication → Users*). Não há cadastro público.

## Estrutura
| Caminho | O que é |
|---|---|
| `src/environments/environment.ts` | URL do Supabase e chave **pública** (`sb_publishable_…`). Nunca a secreta nem a do Asaas |
| `src/app/app.routes.ts` | Rotas; cada página é carregada só quando abre |
| `src/app/core/` | `supabase.service.ts` (cliente único), `auth.service.ts` (sessão em *signal*), `auth.guard.ts`, `moldura.ts` (barra + menu; o `MENU` lista as páginas), `formato.ts` (dinheiro, EPC, datas) e `regras.ts` (online, estoque baixo, status), ambos testados, `erros.ts` (erros do banco em português), `confirmar.ts` |
| `src/app/paginas/` | Uma pasta por tela: `login/`, `painel/` (tela inicial; contas em `painel.logica.ts`, testadas), `produtos/`, `tags/`, `vendas/`, `carrinhos/` |
| `public/` | Ícones e `manifest.webmanifest` do PWA |
| `vercel.json` | Publicação na Vercel (todas as rotas → `index.html`) |

Página nova: crie `paginas/<nome>/<nome>.ts`, ponha a rota em `app.routes.ts` e o item no `MENU` de `core/moldura.ts`.
Copie o molde de `paginas/produtos/` (serviço com `async/await` + componente com *signals*).

Regras:
- Dinheiro no banco é sempre em **centavos**; use `reais()` e `campoParaCentavos()` de `core/formato.ts`.
- Com OnPush (padrão do Angular 22), todo estado que aparece na tela fica em `signal()`.
- Toda mudança no banco é uma **migration** em `supabase/migrations/` (nada de mexer em tabela pelo painel).
  A tela de Tags usa a função `associar_tag` (migration `20261204000001`): aplique com
  `python tools/aplicar_migrations.py --testar` antes de usar "Escolher produto" nas tags lidas.
- O gráfico do Painel usa ng2-charts/Chart.js registrando só as peças de barras, e só na página do Painel.

## Publicar na Vercel
1. Na Vercel: *Add New → Project* → importar o repositório `smart-cart-software` (a dona do repositório precisa
   autorizar o app da Vercel no GitHub).
2. **Root Directory: `admin`**. O resto vem do `vercel.json` (build `npm run build`, saída `dist/admin/browser`).
3. Deploy. A cada push na `main` a Vercel publica de novo; branches viram *previews*.

Não há variáveis de ambiente para cadastrar: a URL e a chave pública estão no `environment.ts`.
No celular, abra a URL e use *Instalar app* / *Adicionar à tela inicial*.
