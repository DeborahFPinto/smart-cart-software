# Supabase (banco + Edge Functions)

Projeto **`smart-cart-db`**, ref `inyfohkrnmkoxtohldil`, região São Paulo (sa-east-1).
Contrato (tabelas e API): seção 4 do [`docs/PLANO_SOFTWARE.md`](../docs/PLANO_SOFTWARE.md).

| Pasta / arquivo | O que é |
|---|---|
| `migrations/` | Todo o esquema do banco: tabelas, triggers, views, segurança. **Toda mudança no banco é uma migration nova** |
| `seed.sql` | Dados de teste: 7 produtos fictícios e as 11 tags que temos (pode rodar mais de uma vez). Regra: produto custa **no mínimo R$ 5,00** (mínimo do PIX no Asaas) |
| `testes/regras.sql` | Confere as regras automáticas (versão do catálogo, baixa de estoque, restrições) e desfaz tudo no final |
| `functions/carrinho/` | Edge Function que o carrinho chama (`/catalogo`, `/status`, `/cobranca`); exemplos em [`docs/API.md`](../docs/API.md) |
| `functions/asaas-webhook/` | Edge Function que o Asaas chama quando uma cobrança é paga/vence/é removida |
| `functions/_shared/` | Código comum às duas funções |
| `functions/testes/` | Testes da lógica das funções (`npx deno test supabase/functions/testes/`) |
| `config.jsonc` | Configuração do Supabase CLI (vale para o ambiente local; o projeto na nuvem é configurado no painel) |

## Primeira vez nesta máquina
Não precisa instalar nada além do Node (o CLI roda por `npx`) e **não precisa de Docker**.
```bash
npx supabase login                                     # abre o navegador
npx supabase link --project-ref inyfohkrnmkoxtohldil
```
No CLI 3, os comandos de banco usam o ambiente **local** (Docker) por padrão: para o projeto na nuvem, sempre `--remote`.

## Mudar o banco
1. Criem um arquivo novo em `migrations/` com o nome `AAAAMMDDHHMMSS_o_que_faz.sql` (data/hora atual).
   **Nunca editem uma migration que já foi aplicada**; para corrigir, façam outra.
2. Apliquem: `python tools/aplicar_migrations.py --testar` (aplica só as pendentes e roda os testes).
3. Commitem a migration na branch da fase.

Não criem nem alterem tabelas pelo painel do Supabase: o banco e o repositório deixam de bater.

## Consultas rápidas
```bash
npx supabase db query --remote --read-only "select * from produtos order by id"
npx supabase db advisors --remote                     # avisos de segurança/desempenho do Supabase
```

## Edge Functions
```bash
npx deno test supabase/functions/testes/                                         # testes (sem rede)
npx supabase functions deploy carrinho asaas-webhook --use-api --remote=inyfohkrnmkoxtohldil --yes   # publica, sem Docker
python tools/testar_api_carrinho.py                                              # testa catálogo e status
python tools/testar_pagamento.py                                                 # testa a cobrança (sem pagar)
```
As duas rodam com `verify_jwt = false` (`config.jsonc`): a `carrinho` autentica pelo `x-carrinho-token`; a
`asaas-webhook`, pelo `asaas-access-token`. A chave secreta do Supabase vem sozinha no ambiente (`SUPABASE_SECRET_KEYS`).

**Asaas (produção):** `python tools/configurar_asaas.py` confere a conta, cria o cliente fixo "Consumidor SmartCart"
(notificações desligadas), grava os secrets `ASAAS_*` a partir do `.env` e cadastra o webhook "SmartCart". Para trocar a
chave do Asaas, atualize o `.env` e rode de novo. Ver os secrets (só o resumo): `npx supabase secrets list --remote=inyfohkrnmkoxtohldil`.

## Cadastrar um carrinho
```bash
python tools/novo_carrinho.py carrinho-01
```
Gera um token aleatório, grava o **hash** dele na tabela `carrinhos` e o token em `firmware/smartcart/segredos.h`
(fora do git). Lê `SUPABASE_URL` e `SUPABASE_SECRET_KEY` do `.env` da pasta acima do repositório.

## Segurança (resumo)
- RLS ligado em todas as tabelas: **admin logado pode tudo; anônimo não vê nada** (só chama `ping()`).
- O carrinho não acessa as tabelas: fala só com a Edge Function `carrinho`, que usa a chave secreta.
- Chave pública (`sb_publishable_…`): pode ir no admin e no GitHub Actions. Chave secreta (`sb_secret_…`), senha do banco
  e chave do Asaas: **nunca** no git, no admin, no firmware ou no chat.
- Cadastro público de usuários **desligado** no painel (*Authentication → Sign In / Providers*); admins criados à mão
  (*Authentication → Users → Add user*).

## Robô que impede a pausa
`.github/workflows/supabase-acordado.yml` chama `ping()` a cada 2 dias. Precisa dos secrets `SUPABASE_URL` e
`SUPABASE_ANON_KEY` (a chave **pública**) no repositório do GitHub; só a dona do repositório consegue cadastrar.
