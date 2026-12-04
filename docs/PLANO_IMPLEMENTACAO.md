# SmartCart — Plano de implementação (do estado atual até o projeto completo)

Versão de 03/12/2026. Ponto de partida: a `main` do `smart-cart-software` nesta data (firmware do carrinho funcionando
offline, sem banco, sem rede e sem pagamento real). Ponto de chegada: tudo o que o [`PLANO_SOFTWARE.md`](PLANO_SOFTWARE.md)
descreve, cumprindo RF01–RF10 e RNF01–RNF10 da proposta ([`SmartCart.md`](SmartCart.md)).

**Como usar este documento**
- As fases são feitas **em ordem**, uma de cada vez. Cada fase tem a **sua branch** e só entra na `main` quando todos os
  itens de "Pronto quando" estiverem marcados. O passo a passo do git está em [`FLUXO_GIT.md`](FLUXO_GIT.md).
- O "porquê" de cada decisão está no `PLANO_SOFTWARE.md`. Aqui está o "o quê" e o "em que ordem".
- Marquem os `[ ]` à medida que avançam (o próprio commit da fase pode marcar).

---

## 1. Visão geral

| Fase | Branch | Entrega | Requisitos | Depende de | Área (dono no plano) |
|---|---|---|---|---|---|
| 0 | `fase-00-estrutura` | Pastas `firmware/`, `supabase/`, `admin/`; testes automáticos no GitHub | RNF06 | — | todos |
| 1 | `fase-01-banco` | Tabelas, triggers, views, RLS, seed e robô que impede a pausa | RF04, RF05 | 0 | P3 |
| 2 | `fase-02-firmware-modular` | `.ino` dividido em módulos; log de depuração pela UART0; firmware de 10 s gravado | RNF06 | 0 | P1 |
| 3 | `fase-03-api-catalogo` | Edge Function `carrinho` com `/catalogo` e `/status` | RF04 | 1 | P3 |
| 4 | `fase-04-catalogo-local` | Catálogo na LittleFS com busca rápida; carrinho guarda o id do produto | RF04, RNF09 | 2 | P1 |
| 5 | `fase-05-rede` | Wi-Fi numa tarefa separada; sincronização a cada 5 min; status; ícone de Wi-Fi | RF04, RNF08 | 3, 4 | P2 |
| 6 | `fase-06-pagamento-backend` | Asaas (produção); `/cobranca` (criar, consultar, cancelar); `asaas-webhook` | RF06, RF09 | 3 | P2 |
| 7 | `fase-07-pagamento-carrinho` | QR PIX real na tela, espera da confirmação, "Pagamento aprovado" | RF06, RF09, RF10 | 5, 6 | P1 + P2 |
| 8 | `fase-08-firmware-final` | Cancelar compra, bateria, certificado HTTPS, versão 1.0 do firmware | RF10, RNF10 | 7 | P1 |
| 9 | `fase-09-pwa-base` | App Angular (PWA) na VPS: login + Produtos | RF05 | 1 | P4 |
| 10 | `fase-10-pwa-cadastros` | Tags (e tags desconhecidas), Vendas, Carrinhos | RF05 | 9 (e 5 para as tags desconhecidas) | P4 |
| 11 | `fase-11-pwa-painel` | Painel de métricas com gráficos | RF05 | 10 | P4 |
| 12 | `fase-12-validacao` | Testes no carrinho real, documentação e roteiro da demonstração | todos | 8, 11 | todos |

**Marcos** (equivalem às etapas do `PLANO_SOFTWARE.md`):
- **M1, fim da fase 5:** preço alterado no Supabase aparece no carrinho em até 5 min.
- **M2, fim da fase 7:** compra paga de ponta a ponta com PIX real.
- **M3, fim da fase 11:** admin completo no celular.
- **M4, fim da fase 12:** projeto pronto para a apresentação.

**Linear, mas sem fila desnecessária:** a ordem recomendada é a da tabela. Uma fase pode começar antes da anterior
terminar **se as fases da coluna "Depende de" já estiverem na `main`**. Exemplo: a fase 1 (banco) já está em andamento
em paralelo com a fase 2; a fase 9 (PWA) pode começar logo depois da fase 1.

---

## 2. Ajustes em relação ao `PLANO_SOFTWARE.md`

Pequenas mudanças que este plano introduz. Cada uma é aplicada **no `PLANO_SOFTWARE.md` na fase indicada**, avisando o
grupo antes (regra do contrato).

| # | Ajuste | Por quê | Fase |
|---|---|---|---|
| A1 | A pasta do firmware vira `firmware/smartcart/` (o `.ino` passa a se chamar `smartcart.ino`) | Estrutura do plano; a Arduino IDE exige pasta e `.ino` com o mesmo nome | 0 |
| A2 | As Edge Functions rodam com `verify_jwt = false`; o carrinho se identifica **só** pelo `x-carrinho-token` (o `Authorization: Bearer` deixa de ser obrigatório) | O webhook do Asaas não manda JWT do Supabase; as chaves novas do Supabase (`sb_publishable_…`) não são JWT; o carrinho não precisa guardar outra chave | 3 |
| A3 | Restrições extras no banco: EPC só com 24 caracteres hexadecimais maiúsculos; nome do produto com 1 a 30 caracteres | O banco recusa dado que quebraria o carrinho | 1 |
| A4 | Views com `security_invoker = true` | Sem isso, uma view passa por cima do RLS e o anônimo leria as vendas | 1 |
| A5 | O carrinho guarda o **id do produto** (do banco), e não a posição na lista | O catálogo muda enquanto há itens no carrinho; a posição mudaria junto | 4 |
| A6 | Esquema de partição **"Huge APP (3MB No OTA/1MB SPIFFS)"** | Wi-Fi + HTTPS + tela podem passar de 1,25 MB de programa; 1 MB de LittleFS sobra para o catálogo | 4 |
| A0 | **A ligação do YRM100 continua na UART0** (GPIO3/GPIO1, conector P1); o item "mudar para a UART2" sai do plano | O diagrama eletrônico é definitivo (decisão de 03/12/2026). A USB continua dividida com o módulo: depuração só por linhas `#...` e pela tela, e a gravação continua pedindo o procedimento do BOOT | 2 |
| A7 | `vendas` ganha `expira_em` e `verificado_em`; a venda é criada por uma função SQL `criar_venda(...)` | Saber quando o PIX expira; criar venda e itens de uma vez só (atômico); consultar o Asaas se o webhook atrasar | 6 |

---

## 3. O que precisa ser providenciado (fora do código)

| Item | Quem | Antes da fase |
|---|---|---|
| Projeto Supabase criado; Gabriel com acesso a ele (convite para a organização, se o projeto estiver na conta do colega) | colega do banco | 1 |
| URL do projeto (`https://<ref>.supabase.co`) e a chave **pública** (`anon` ou `sb_publishable_…`) | colega do banco | 1 |
| Supabase CLI logado e ligado ao projeto nesta máquina: `npx supabase login` e `npx supabase link --project-ref <ref>` (pede a senha do banco; **quem digita é vocês, no terminal**) | Gabriel | 1 |
| No Supabase Auth: cadastro público **desligado** e as contas dos admins criadas à mão | colega do banco | 1 |
| Secrets do GitHub Actions `SUPABASE_URL` e `SUPABASE_ANON_KEY` no repositório (só a dona do repositório, `DeborahFPinto`, ou um admin consegue) | dona do repositório | 1 |
| Wi-Fi para o carrinho: rede **2,4 GHz** com senha comum (WPA2-Personal). Redes com login institucional (eduroam) não servem; um roteador do celular serve | Gabriel | 5 |
| Chave da API da conta de **produção** do Asaas e uma chave PIX cadastrada nela (decisão de 03/12/2026) | quem tem a conta Asaas | 6 |
| Gravar os secrets do Asaas no Supabase (`npx supabase secrets set ...`): **quem digita é vocês**, a chave não passa pelo chat nem pelo git | Gabriel | 6 |
| Hardware de alimentação definido (bateria + divisor de tensão num pino ADC1 livre) ou a decisão de que não haverá medição | equipe de hardware | 8 |
| ~~Conta na Vercel ligada ao GitHub~~ — trocado pela VPS do Felipe em 03/12/2026 (acesso SSH à VPS) | P4 | 9 |
| Definir o "X cm" do RNF07 e quem participa do teste de usabilidade (RNF01) | todos | 12 |

**Nunca mandar no chat nem colocar no git:** chave do Asaas, `service_role`/`sb_secret_…`, senha do banco, senha do
Wi-Fi, token do carrinho. A chave do Asaas começa com `$`: no terminal, use **aspas simples** (`'$aact_...'`), senão o
`$` é interpretado e a chave chega vazia.

---

## 4. Regras que valem para todas as fases
- Uma branch por fase, saindo da `main` atualizada ([`FLUXO_GIT.md`](FLUXO_GIT.md)).
- A `main` sempre compila e passa nos testes: `bash test/sim/run_all.sh` (e, a partir das fases 3 e 9, os testes das
  funções e o build do admin). O GitHub Actions roda tudo a cada push.
- Comportamento mudou → atualizar o teste/cenário correspondente, o `README.md` e, se for o caso, o `CLAUDE.md`.
- Contrato mudou (seção 4 do `PLANO_SOFTWARE.md`) → avisar o grupo **antes** e atualizar o documento na mesma branch.
- Textos que aparecem na tela do carrinho: **sem acento** (a fonte só tem ASCII).
- Segredos: `segredos.h` e `.env` estão no `.gitignore`; no git vão só os arquivos `*.exemplo`.

---

## 5. Fases

### Fase 0 — Estrutura do repositório
Branch `fase-00-estrutura` · RNF06 · depende de: nada

**Objetivo:** deixar as pastas como o plano prevê e ligar os testes automáticos, para que a `main` nunca quebre sem ninguém ver.

**Tarefas**
- [x] `git mv yrm100_teste firmware/smartcart` e `yrm100_teste.ino` → `smartcart.ino` (o `git mv` preserva o histórico).
- [x] Ajustar os caminhos que apontam para a pasta antiga: `test/sim/*` (includes e `run_all.sh`), `test/*.cpp`,
      `tools/gerar_produtos_h.py` (saída do `produtos.h`), `platformio.ini` (`src_dir`), `README.md`, `CLAUDE.md`.
- [x] `firmware/smartcart/segredos.exemplo.h` com valores fictícios (Wi-Fi, URL da API, id e token do carrinho) e a
      instrução "copie para `segredos.h`".
- [x] `npx supabase init` → cria `supabase/config.toml`. Pasta `admin/` com um `README.md` dizendo "vem na fase 9".
- [x] `.gitattributes`: `*.sh text eol=lf` (o `run_all.sh` com CRLF não roda no Linux do GitHub).
- [x] `.github/workflows/testes.yml`: em todo push e pull request, Ubuntu + `g++` + `bash test/sim/run_all.sh`.
- [x] Atualizar a tabela "Estrutura" do `CLAUDE.md` e o comando do `arduino-cli` (pasta nova).

**Pronto quando**
- [x] `run_all.sh` passa no PC e no GitHub Actions (selo verde no commit).
- [x] O firmware compila com o `arduino-cli` a partir de `firmware/smartcart/` e abre na Arduino IDE.
- [x] `git log --follow firmware/smartcart/carrinho.h` mostra o histórico antigo.

---

### Fase 1 — Banco de dados (Supabase)
Branch `fase-01-banco` · RF04, RF05 · depende de: 0

**Objetivo:** o banco da seção 4.2 do `PLANO_SOFTWARE.md`, **versionado em migrations**, com dados de teste e o robô
que impede a pausa. O colega que já está criando o banco faz esta fase.

> Se parte do banco já foi criada pelo painel do Supabase, o SQL que foi rodado vira a primeira migration (copiem do
> histórico do *SQL Editor*). A partir daí, **toda mudança no banco é uma migration nova** no git; nada de alterar
> tabela direto no painel, senão o repositório e o banco deixam de bater.

**Tarefas**
- [x] `supabase/migrations/<data>_tabelas.sql`: as 7 tabelas da seção 4.2, mais:
      `check (epc ~ '^[0-9A-F]{24}$')` em `tags` e `tags_desconhecidas`; `check (char_length(nome) between 1 and 30)`
      em `produtos`; índices em `tags(produto_id)`, `vendas(criado_em)` e `vendas(status)`.
- [x] `<data>_triggers.sql`:
      `atualizado_em = now()` em `produtos`; versão do catálogo (`catalogo.versao + 1` em qualquer insert, update ou delete
      de `produtos` e `tags`, trigger *por comando*); baixa de estoque **só na transição** de status para `pago`
      (sem baixar duas vezes) preenchendo `pago_em`.
- [x] `<data>_views.sql`: `vendas_por_dia` (dia no fuso `America/Sao_Paulo`, nº de vendas pagas, faturamento,
      ticket médio) e `produtos_mais_vendidos` (só vendas pagas), as duas com `with (security_invoker = true)`.
- [x] `<data>_seguranca.sql`: RLS ligado em todas as tabelas; política "autenticado pode tudo" em cada uma; nenhuma
      política para `anon`; função `ping()` com `grant execute ... to anon` (seção 5.3).
- [x] `supabase/seed.sql`: 6 a 8 produtos fictícios com preço e os 11 EPCs de `produtos.json` (alguns produtos com 2 tags,
      para testar o agrupamento) e o `carrinho-01`.
- [x] `tools/novo_carrinho.py`: gera um token aleatório para um carrinho e imprime **(a)** a linha para o `segredos.h`
      e **(b)** o `insert` em `carrinhos` com o **hash SHA-256** do token (o banco nunca guarda o token).
- [x] `.github/workflows/supabase-acordado.yml` (seção 5.3). Usar só o cabeçalho `apikey`, que funciona tanto com a
      chave `anon` antiga quanto com a `sb_publishable_…`.
- [x] Aplicar: `python tools/aplicar_migrations.py --seed --testar` (sem senha e sem Docker; ver `supabase/README.md`).
      Com a senha do banco funcionando, `npx supabase db push --remote` também serve (no CLI 3, sem `--remote` ele
      tenta o banco local, que exige Docker).
- [x] `supabase/README.md`: como aplicar migrations, rodar o seed e cadastrar um carrinho.

**Pronto quando**
- [x] `python tools/aplicar_migrations.py --listar` diz que está tudo aplicado (banco = repositório).
- [x] `curl` com a chave pública em `/rest/v1/produtos` devolve **lista vazia ou erro** (o RLS barra o anônimo); em
      `/rest/v1/vendas_por_dia` também.
- [x] `/rest/v1/rpc/ping` responde a hora.
- [x] O workflow "Supabase acordado" rodado à mão na aba Actions fica verde (só dá para disparar depois que ele está na `main`). Verde em 03/12/2026.
- [x] Alterar um preço aumenta `catalogo.versao` em 1; mudar só o estoque não aumenta (`supabase/testes/regras.sql`).
- [x] Marcar uma venda de teste como `pago` baixa o estoque **uma vez**; marcar de novo não baixa outra vez
      (`supabase/testes/regras.sql`).
- [x] `npx supabase db advisors --remote` sem avisos.
- [x] Contas dos admins criadas (03/12/2026; senhas temporárias entregues em particular) e login testado: admin lê as tabelas.
- [x] Cadastro público desligado no Auth (conferir: `GET /auth/v1/settings` deve mostrar `"disable_signup": true`). Confirmado em 03/12/2026.

---

### Fase 2 — Firmware modular
Branch `fase-02-firmware-modular` · RNF06 · depende de: 0

**Objetivo:** dividir o `.ino` de ~1100 linhas em módulos **sem mudar o comportamento**, e preparar a depuração das
próximas fases (rede, pagamento) sem mexer na ligação: o módulo **continua na UART0** (ajuste A0), então a USB segue
dividida com ele e `Serial.print` continua proibido.

**Tarefas**
- [x] Separar em `config.h` (todos os `#define`), `estado.h` (globais), `log.h` (saída e `LOG`), `app.h` (produtos,
      telas, eventos do carrinho, toque), `rfid.h` (protocolo, detecção, inventário), `comandos_usb.h` e
      `diagnostico.h`. O `smartcart.ino` ficou só com `setup()` e `loop()` (blocos movidos sem alteração).
- [x] Código morto: nada a remover (`ABSENT_MS` ainda é usado pela presença das tags no diagnóstico).
- [x] `log.h`: um único jeito de registrar mensagens de depuração, por cima do `echo()`: linhas `#LOG,<modulo>,<texto>`
      em ASCII (sem acento, sem 0xBB, sem bytes ≥ 0x7E), que o módulo ignora e o PC lê. Ligável por módulo em `config.h`
      (ex.: `LOG_REDE 1`). As fases 5 a 8 usam isso para depurar Wi-Fi e pagamento.
- [x] `tools/monitor_carrinho.py` mostra também as linhas `#LOG` (com filtro por módulo).
- [x] Os dois modos do simulador (`uart0` e `usb`) continuam testados; o padrão do firmware segue `uart0`.
- [x] `README.md`: tirar a recomendação de mudar para o conector P3 (a ligação atual é a definitiva).
- [x] Compilar e **gravar na placa** (sai finalmente o firmware com a remoção automática em 10 s).

**Pronto quando**
- [x] `run_all.sh` passa (16 cenários + testes do protocolo e do carrinho; o cenário 1 confere o `#LOG`).
- [x] Na placa: mesmas leituras, mesma tela, remoção em 10 s; `tools/monitor_carrinho.py` mostra as linhas `#LOG`
      sem atrapalhar a leitura das tags.
- [x] Nenhum módulo novo passa de ~350 linhas (`ui_carrinho.h` e `lcd_ui.h` já eram separados e ficaram como estavam).
Mesclada na `main` em 03/12/2026 antes do teste na placa (decisão do Gabriel). Teste na placa no mesmo dia, com o
firmware da `main`: 3 tags, 598 leituras em 3 min, itens adicionados na hora, remoção automática aos 10,0 s, [-]/[+]
funcionando e `#LOG,RFID,configurado...` no monitor. (Nesse dia o CH340 apareceu na COM17.)

---

### Fase 3 — API do carrinho: catálogo e status
Branch `fase-03-api-catalogo` · RF04 · depende de: 1

**Objetivo:** a Edge Function `carrinho` respondendo `GET /catalogo` e `POST /status` exatamente como na seção 4.1.

**Tarefas**
- [x] `supabase/functions/carrinho/index.ts` (entrada e saída HTTP) + `logica.ts` (validação e montagem das respostas,
      **sem acesso à rede**, para poder testar). Catálogo e batimento são funções SQL (`catalogo_atual`,
      `carrinho_status`, migration `…000006`), só para a chave secreta.
- [x] `supabase/config.jsonc`: `verify_jwt = false` para `carrinho` (ajuste A2; a `asaas-webhook` entra na fase 6).
      Seção 4.1 do `PLANO_SOFTWARE.md` atualizada.
- [x] Autenticação: SHA-256 do `x-carrinho-token` comparado com `carrinhos.token_hash`; errado ou ausente → `401`.
- [x] `GET /catalogo?versao=N`: `304` se `N` é a versão atual; senão a versão, os produtos **ativos** e as tags desses
      produtos (EPC em maiúsculas, preço em centavos).
- [x] `POST /status`: atualiza `ultimo_contato`, `bateria` e `fw` do carrinho; grava em `tags_desconhecidas` os EPCs que
      não estão em `tags` (no máximo 50 por chamada; EPC inválido é ignorado).
- [x] Erros sempre `{"erro": "mensagem curta sem acento"}` com `400`/`401`/`404`/`405`.
- [x] Testes de `logica.ts` com `npx deno test` (`supabase/functions/testes/`); job novo no `testes.yml`.
- [x] Deploy: `npx supabase functions deploy carrinho --use-api` (sem Docker).
- [x] `docs/API.md`: cada rota com um exemplo de `curl` e a resposta.

**Pronto quando**
- [x] `curl` sem token ou com token errado → `401`.
- [x] `curl /catalogo?versao=0` → JSON com os produtos do seed; com a versão atual → `304`.
- [x] Alterar um preço no painel → a versão sobe e o `curl` seguinte traz o preço novo.
- [x] `curl -X POST /status` com um EPC desconhecido → ele aparece em `tags_desconhecidas`; `ultimo_contato` atualizado.
- [x] Testes do Deno passando no GitHub Actions.

Os quatro primeiros itens são conferidos de uma vez por `python tools/testar_api_carrinho.py` (verde em 03/12/2026).

---

### Fase 4 — Catálogo local no carrinho (LittleFS)
Branch `fase-04-catalogo-local` · RF04, RNF09 · depende de: 2

**Objetivo:** o carrinho usar um catálogo carregado da flash, no mesmo formato da rota `/catalogo`, em vez do
`produtos.h` compilado.

**Tarefas**
- [x] ~~Instalar a ArduinoJson 7~~ → **trocada por um leitor de JSON em fluxo próprio** (no `catalogo.h`, ~200 linhas):
      o JSON do catálogo cheio tem ~250 KB e a placa não tem PSRAM, então ele é lido um byte de cada vez direto do
      arquivo, sem montar o documento na memória; e não entra dependência nova no firmware, nos testes nem no CI.
- [x] `catalogo.h` (C++ puro, testável no PC): lê o JSON da rota `/catalogo`; guarda produtos (id, nome, preço) e tags
      (EPC em **12 bytes binários** + id do produto) em vetores ordenados; busca binária por EPC e por id.
      Nomes passam pelo `foldAscii` (agora em `texto.h`) ao carregar. Carga tudo-ou-nada: JSON inválido não apaga o catálogo atual.
- [x] Limites com folga para o RNF09: 1000 produtos e 4000 tags (~101 KB medidos no teste). Medir o heap livre na placa e ajustar.
- [x] `carrinho.h` agrupa pelo **id do produto** (ajuste A5); tag sem produto continua aparecendo como "sem cadastro".
- [x] Na inicialização: monta a LittleFS (formata se estiver corrompida), lê `/catalogo.json`; se não houver ou estiver
      inválido, usa o `produtos.h` de reserva (`catalogo_flash.h`). A reserva é o próprio JSON da rota `/catalogo` dentro
      do `produtos.h`, lido pelo mesmo leitor; `tools/gerar_produtos_h.py` gera a partir de `catalogo_reserva.json`
      (`--baixar` pega o catálogo atual da API) ou do `produtos.json` antigo.
- [x] Troca de catálogo com itens no carrinho: as linhas mantêm o id; nome e preço passam a vir do catálogo novo; produto
      que sumiu aparece como "indisponivel" (`aoTrocarCatalogo()` redesenha; quem troca é a fase 5).
- [x] Esquema de partição Huge APP (ajuste A6): `--fqbn esp32:esp32:esp32:PartitionScheme=huge_app` e a mesma opção no
      menu da Arduino IDE; anotar no `CLAUDE.md`. (`platformio.ini` também.)
- [x] `test/catalogo_test.cpp`: JSON válido, inválido, vazio, 1000 produtos, EPC inexistente, troca de catálogo com o
      carrinho cheio. No simulador: cenários 9 (catálogo da flash + troca) e 10 (arquivo estragado → reserva).

**Pronto quando**
- [x] Testes do PC passam (inclusive o de 1000 produtos e 4000 tags).
- [ ] Na placa, sem arquivo na flash, o carrinho funciona igual com o catálogo de reserva.
- [x] Heap livre anotado no `README.md`: 231 800 bytes com a reserva; ~125 KB estimados com o catálogo cheio (231 800 − ~103 000).

---

### Fase 5 — Rede no carrinho e sincronização (marco M1)
Branch `fase-05-rede` · RF04, RNF08 · depende de: 3, 4

**Objetivo:** o carrinho conectar no Wi-Fi sem nunca travar a leitura nem a tela, manter o catálogo atualizado e mandar
o status.

**Tarefas**
- [x] `segredos.h` (fora do git): SSID, senha, URL base das funções, id e token do carrinho (`tools/novo_carrinho.py`).
      Sem ele o firmware compila sem rede (`USE_REDE 0`, via `__has_include` no `config.h`).
- [x] `rede.h` + `rede_wifi.h`: tarefa FreeRTOS no **núcleo 0**; fila de pedidos (o `loop` põe, a tarefa executa) e fila de
      respostas (o `loop` lê sem esperar). Reconexão com espera crescente (1, 2, 4… até 60 s). A tarefa não escreve na
      tela nem na serial (no modo UART0 a serial é a linha do módulo): o log dela vai pela fila e o `loop` imprime.
- [x] HTTPS com `WiFiClientSecure` + `setInsecure()` por enquanto (o certificado entra na fase 8); timeout de 8 s.
- [x] Catálogo: `GET /catalogo?versao=<atual>` na inicialização e a cada **5 min** (`REDE_CATALOGO_MS` em `config.h`).
      Se vier `200`: grava em `/catalogo.tmp`, valida, renomeia para `/catalogo.json` e entrega o catálogo já montado
      (na tarefa de rede); o `loop` só troca o ponteiro (nunca no meio de uma leitura). Falha: tenta de novo em 30 s.
- [x] Status: `POST /status` a cada 5 min (e ao ligar) com `bateria` (`null` até a fase 8), `fw` (`FW_VERSAO` em
      `config.h`) e os EPCs lidos sem produto (sem repetir, no máximo 20; saem da lista quando a API confirma).
- [x] `api.h` (C++ puro): monta e lê os JSON do contrato; testes no PC (`test/api_test.cpp`).
- [x] Tela: ícone de Wi-Fi no cabeçalho (conectado / sem rede); na tela de diagnóstico, a versão do catálogo e há quanto
      tempo sincronizou (o carrinho não tem relógio).
- [x] O simulador usa um transporte de mentira (`USE_REDE 2`): o cenário 11 testa catálogo, status, tag sem cadastro,
      troca de catálogo e Wi-Fi caindo, sem ESP32.

**Pronto quando** (marco M1)
- [ ] Preço alterado no painel do Supabase aparece no carrinho em **até 5 min**, sem reiniciar.
- [ ] Wi-Fi desligado no meio da compra: o carrinho continua lendo, somando e respondendo ao toque (RNF08); quando a rede
      volta, ele reconecta sozinho.
- [ ] Desligar e religar o carrinho sem Wi-Fi: ele sobe com o último catálogo salvo.
- [ ] Uma tag sem cadastro lida pelo carrinho aparece em `tags_desconhecidas`; `ultimo_contato` atualiza a cada 5 min.
- [ ] O tempo da tag até a tela continua dentro de 1,5 s (RNF02) com a rede ativa.

---

### Fase 6 — Pagamento no backend (Asaas em produção)
Branch `fase-06-pagamento-backend` · RF06, RF09 · depende de: 3

**Objetivo:** as rotas de cobrança e o webhook funcionando com `curl`, antes de mexer no carrinho. A conta é a de
**produção**: cada teste pago é um PIX real (tarifa por PIX recebido), então testem com um produto de preço baixo.

**Tarefas**
- [x] Preparação no Asaas (uma vez): chave PIX cadastrada; cliente fixo "Consumidor SmartCart" criado por
      `POST /customers` (CPF/CNPJ real exigido em produção: o do dono da conta ou de um membro, com autorização); `id` anotado.
      Feito por `tools/configurar_asaas.py` (cliente com notificações desligadas; o CPF não fica no repositório).
- [x] Secrets no Supabase (gravados por `tools/configurar_asaas.py` a partir do `.env`, conferidos pelo SHA-256): `ASAAS_API_KEY`, `ASAAS_BASE_URL`, `ASAAS_CLIENTE_ID`,
      `ASAAS_WEBHOOK_TOKEN` (token aleatório de 32+ caracteres, gerado na hora).
- [x] Migration (ajuste A7): colunas `expira_em` e `verificado_em` em `vendas`; função SQL `criar_venda(sessao,
      carrinho, itens)` que, numa única transação, confere os produtos (ativos, com preço), calcula o total com os
      preços do banco e cria a venda e os itens.
- [x] `POST /cobranca`: valida (sessão UUID, 1 a 48 itens, qtd 1 a 99, sem produto repetido); **mesma sessão devolve a
      mesma venda**; chama `criar_venda`; cria a cobrança no Asaas (`billingType PIX`, `value` em reais,
      `dueDate` = hoje no fuso de São Paulo, `externalReference` = id da venda); busca o `pixQrCode`; salva
      `asaas_payment_id`, `pix_payload` e `expira_em`. Asaas falhou → venda `cancelado` e resposta `502`.
- [x] `GET /cobranca/{id}`: devolve o status. Se ainda `aguardando`: passou de `expira_em` → `expirado`; e, no máximo a
      cada 15 s (`verificado_em`), consulta o Asaas, como rede de segurança caso o webhook atrase.
- [x] `DELETE /cobranca/{id}`: `aguardando` → remove a cobrança no Asaas e marca `cancelado`; já `pago` → `409` com
      `{"status": "pago"}`.
- [x] `supabase/functions/asaas-webhook/index.ts`: confere o cabeçalho `asaas-access-token` (senão `401`);
      `PAYMENT_RECEIVED`/`PAYMENT_CONFIRMED` → `pago` (vale também para venda cancelada ou expirada: dinheiro recebido
      é venda paga); `PAYMENT_OVERDUE` → `expirado`; `PAYMENT_DELETED` → `cancelado` se ainda aguardando. Evento repetido
      não muda nada. Responde `200` rápido para todo evento válido, mesmo os que ignora.
- [x] Cadastrar o webhook no Asaas (URL da função + `ASAAS_WEBHOOK_TOKEN`, eventos de cobrança): pela API, no
      `tools/configurar_asaas.py` (webhook "SmartCart"; a conta tem outro webhook, de outro sistema, que não é tocado).
- [x] Confirmar se o Asaas tem
      **valor mínimo** de cobrança PIX: **R$ 5,00** (confirmado em 03/12/2026); a API responde `409` antes de criar a venda.
- [x] Testes do Deno para a validação e para a interpretação dos eventos; `docs/API.md` com o fluxo completo em `curl`.

**Pronto quando**
- [x] `curl POST /cobranca` → `venda_id`, `valor` e um `pix_payload` que o app do banco lê como PIX (gerar o QR no PC).
- [x] Repetir o mesmo `POST` → mesma venda, nenhuma cobrança nova no Asaas.
- [x] Pagar o PIX com o app do banco → `GET /cobranca/{id}` vira `pago` em poucos segundos; o estoque baixa **uma vez**, mesmo com o
      webhook chegando duas vezes.
- [x] `DELETE` → `cancelado` no banco e cobrança removida no Asaas.
- [x] Webhook com token errado → `401`; produto inativo no `POST` → `409`.

Os itens sem pagamento são conferidos por `python tools/testar_pagamento.py`; o PIX pago, por `--pagar`.
PIX real de R$ 5,00 pago em 03/12/2026: `pago` em 116 s, estoque 60 -> 58 uma vez só, webhook repetido sem efeito,
`DELETE` da venda paga -> `409`.

---

### Fase 7 — Pagamento no carrinho (marco M2)
Branch `fase-07-pagamento-carrinho` · RF06, RF09, RF10 · depende de: 5, 6

**Objetivo:** trocar o QR de demonstração pelo PIX de verdade, do "Finalizar" até a tela de sucesso.

**Tarefas**
- [ ] `pagamento.h` (C++ puro): máquina de estados `OCIOSO → CRIANDO → AGUARDANDO → PAGO`, com saídas `CANCELANDO`,
      `EXPIRADO` e `ERRO`. Recebe eventos (resposta da rede, toque, mudança no carrinho, tempo) e diz o que fazer;
      testada no PC (`test/pagamento_test.cpp`).
- [ ] Sessão: UUID v4 com `esp_random()`; o mesmo UUID é reusado nas novas tentativas da mesma finalização, e um novo é
      gerado a cada nova finalização.
- [ ] Telas: "Gerando PIX..." → QR + valor **devolvido pelo servidor** + "Aguardando pagamento..." + **Cancelar** →
      "Pagamento aprovado!" por alguns segundos → carrinho limpo (as tags pagas ficam ignoradas até sumirem, como hoje).
      QR com pelo menos 200 px de lado (a `tft.qrcode()` já aumenta a versão sozinha).
- [ ] Consulta do status a cada 3 s enquanto `AGUARDANDO`.
- [ ] Carrinho congelado durante o pagamento: tag entrou ou saiu → `DELETE` da cobrança e volta para a lista com
      "Carrinho mudou, finalize de novo".
- [ ] Erros: sem rede ou `502` → "Sem conexao - tente de novo" (botões "Tentar de novo" e "Voltar"), sem perder o
      carrinho; `expirado` → "PIX expirou" e opção de gerar outro; `409` → mostra a mensagem do servidor.
- [ ] "Simular pagamento" só existe com `MODO_DEMO 1` (padrão `0`).
- [ ] Cenários novos no simulador para as telas (com as respostas da rede injetadas).

**Pronto quando** (marco M2)
- [ ] Finalizar → QR na tela → lido por **2 apps de banco diferentes** → pagar com PIX real → "Pagamento aprovado" no
      carrinho → venda `pago` no banco → estoque baixado → carrinho vazio.
- [ ] Cancelar no QR → venda `cancelado` e carrinho intacto.
- [ ] Wi-Fi desligado durante o QR → mensagem de erro, carrinho intacto; Wi-Fi de volta → "Tentar de novo" funciona sem
      criar venda duplicada.
- [ ] Item colocado ou tirado durante o QR → cobrança cancelada e aviso na tela.

---

### Fase 8 — Firmware final (cancelar compra, bateria, segurança)
Branch `fase-08-firmware-final` · RF10, RNF10 · depende de: 7

**Objetivo:** fechar o que falta no firmware e marcar a versão 1.0.

**Tarefas**
- [ ] **Cancelar compra (RF10):** botão na tela da lista → "Cancelar a compra e esvaziar o carrinho?" → "Sim" limpa
      tudo (com cobrança aberta, faz o `DELETE` antes). Tags que continuam no cesto ficam ignoradas até sumirem.
- [ ] **Bateria (RNF10), se houver hardware de medição:** `energia.h` lê a tensão por divisor resistivo num pino do
      **ADC1** (o ADC2 não funciona com o Wi-Fi ligado), média de 16 leituras, tabela tensão → %, com histerese.
      Ícone de bateria no cabeçalho; abaixo de **15%**, aviso na tela; abaixo de 5%, aviso fixo "Bateria critica".
      A % vai no `POST /status`.
      **Sem hardware de medição** (ex.: power bank comum): `BATERIA_PINO -1` desliga tudo, o status manda `null`, e o
      RNF10 fica registrado como dependente de hardware.
- [ ] **HTTPS de verdade:** trocar o `setInsecure()` pelo `setCACert()` com o certificado raiz usado pelo
      `*.supabase.co`; anotar a validade no `README.md`.
- [ ] `FW_VERSAO "1.0.0"`; revisão final dos textos da tela (legibilidade, RNF01); limpeza de código de diagnóstico que
      não for mais útil (o `RFID_EXPERIMENTO` fica).
- [ ] Cenários do simulador: cancelar compra; aviso de bateria (leitura do ADC simulada).

**Pronto quando**
- [ ] Cancelar compra funciona com e sem cobrança aberta.
- [ ] A % na tela bate com um multímetro (±5%) e o aviso aparece abaixo de 15% (ou o RNF10 está documentado como
      dependente de hardware).
- [ ] Com o certificado certo, as chamadas funcionam; com um certificado errado, falham (prova de que está verificando).
- [ ] `run_all.sh` passa com todos os cenários.

---

### Fase 9 — PWA do admin: base + Produtos
Branch `fase-09-pwa-base` · RF05 · depende de: 1

**Objetivo:** o app Angular publicado, instalável no celular, com login e o cadastro de produtos. Esta tela serve de
molde para as outras.

**Tarefas**
- [x] `ng new admin --style=css --ssr=false` dentro do repositório; `ng add @angular/material`; `ng add @angular/pwa`;
      `npm i @supabase/supabase-js`; `ng generate environments`. (Angular 22: OnPush e sem zone.js por padrão; testes com Vitest.)
- [x] `core/supabase.service.ts` (cliente único), `core/auth.service.ts` (sessão em *signal*), `core/auth.guard.ts`.
- [x] Layout: barra superior + menu lateral (Produtos, Tags, Vendas, Painel, Carrinhos) + sair.
- [x] Login com e-mail e senha; mensagem clara para senha errada.
- [x] **Produtos:** tabela com busca, ordenação e paginação; criar e editar num diálogo (SKU, nome até 30 caracteres,
      preço digitado em reais e salvo em centavos, estoque, ativo); aviso de sucesso ou erro.
- [x] Ícones e nome "SmartCart Admin" no `manifest.webmanifest`.
- [x] Hospedagem: Nginx na VPS do Felipe em https://smartcart.169.58.102.121.nip.io (decisão de 03/12/2026, no lugar da
      Vercel, para não depender da autorização do repositório): site em `admin/deploy/nginx-smartcart.conf` com todas as
      rotas → `index.html`, HTTPS pelo certbot, publicação com `tools/publicar_admin_vps.sh`. O `vercel.json` ficou como
      alternativa. Variáveis no `environment.ts` (URL e chave **pública**).
- [x] Job no `testes.yml`: `npm ci`, `npx ng test` e `npx ng build` em `admin/`.
- [x] `admin/README.md`: como rodar (`npx ng serve`) e publicar.

**Pronto quando**
- [ ] Sem login, qualquer rota leva ao login; com login, as telas abrem.
- [ ] Produto criado ou editado no admin aparece no banco, e a versão do catálogo sobe.
- [ ] URL do admin abre no celular e o navegador oferece "Instalar app"; atualizar a página em `/produtos` não dá 404.
- [x] Nenhuma chave secreta no código do admin (só a URL e a chave pública).

---

### Fase 10 — PWA do admin: Tags, Vendas e Carrinhos
Branch `fase-10-pwa-cadastros` · RF05 · depende de: 9 (e 5 para testar as tags desconhecidas com o carrinho)

**Tarefas**
- [x] **Tags:** lista EPC → produto, com busca; adicionar à mão (24 caracteres hexadecimais, convertido para
      maiúsculas); trocar o produto; excluir.
- [x] **Tags lidas e não cadastradas:** lista de `tags_desconhecidas` (EPC, carrinho, quando); escolher o produto e
      salvar. Isso grava em `tags` e apaga de `tags_desconhecidas` numa função SQL `associar_tag(epc, produto)` (nova
      migration `…20261204000001_associar_tag.sql`, testada em `supabase/testes/regras.sql`), para não ficar pela
      metade. Opção "descartar". **Aplicar no banco:** `python tools/aplicar_migrations.py --testar`.
- [x] **Vendas:** lista com status (cor por status), valor, data e carrinho; filtro por status e período; detalhe com os
      itens, as quantidades e os preços da época.
- [x] **Carrinhos:** online se o último contato foi há menos de 10 min; bateria; versão do firmware.
- [x] **Estoque:** destaque em Produtos para estoque baixo (≤ 5) ou negativo.

**Pronto quando**
- [ ] Etiqueta nova passada perto do carrinho aparece em "não cadastradas" em até 5 min; associada no admin, o carrinho a
      reconhece na sincronização seguinte (fluxo sem cabo USB do `PLANO_SOFTWARE.md`).
- [ ] As vendas pagas na fase 7 aparecem com os itens corretos.
- [ ] Carrinho desligado aparece como offline em até 10 min.

---

### Fase 11 — PWA do admin: Painel de métricas (marco M3)
Branch `fase-11-pwa-painel` · RF05 · depende de: 10

**Tarefas**
- [x] Cartões: faturamento de hoje e dos últimos 7 dias, nº de vendas, ticket médio (view `vendas_por_dia`).
- [x] Gráfico de barras: faturamento por dia nos últimos 14 dias (**ng2-charts**).
- [x] Gráfico ou tabela: 10 produtos mais vendidos (view `produtos_mais_vendidos`).
- [x] Só vendas **pagas** entram nas contas; datas no fuso de São Paulo.
- [x] O Painel vira a tela inicial depois do login.

**Pronto quando** (marco M3)
- [ ] Os números batem com uma consulta SQL feita à mão no painel do Supabase.
- [ ] O admin inteiro funciona no celular (telas legíveis, tabelas com rolagem horizontal quando precisa).

---

### Fase 12 — Validação no carrinho real e entrega (marco M4)
Branch `fase-12-validacao` · todos os requisitos · depende de: 8, 11

**Tarefas**
- [ ] **Remoção automática (10 s):** gravar as leituras com produtos parados no cesto por 10 min e rodar
      `tools/analisar_lacunas.py`; meta: **nenhuma** remoção falsa. Se houver, ajustar o tempo e anotar a decisão.
- [ ] **RNF02:** medir o tempo da tag até a tela (vídeo a 60 fps ou registro de tempo), com e sem Wi-Fi; meta ≤ 1,5 s.
- [ ] **RNF07:** tags fora do cesto a X cm não podem entrar; ajustar a potência ou a blindagem e registrar em `medicoes/`.
- [ ] **RNF08:** Wi-Fi caindo durante a compra e durante o pagamento (roteiro com os resultados).
- [ ] **RNF09:** catálogo com 1000 produtos (`tools/gerar_seed_grande.py` para teste) → tempo de inicialização, heap livre,
      tempo de busca; depois, voltar ao seed normal.
- [ ] **RNF01:** teste com 3 ou mais pessoas de fora do grupo; ajustar o que confundir.
- [ ] Teste de ponta a ponta completo, 5 compras seguidas, conferindo estoque e vendas no admin.
- [ ] Documentação final: `README.md` de cada área (firmware, `supabase/`, `admin/`), `docs/API.md`, tabelas de situação
      do `PLANO_SOFTWARE.md` atualizadas, `CLAUDE.md`.
- [ ] `docs/ROTEIRO_DEMO.md`: preparação (projeto Supabase ativo, carrinho carregado, Wi-Fi, admin logado no celular) e o
      passo a passo da apresentação, com plano B sem internet.
- [ ] Combinar quem paga os PIX da demonstração e o preço dos produtos de teste (tarifa por PIX recebido).

**Pronto quando** (marco M4)
- [ ] Cada RF e RNF da tabela da seção 6 tem uma evidência registrada (teste, medição ou vídeo).
- [ ] A demonstração foi ensaiada do início ao fim pelo menos uma vez.

---

## 6. Cobertura dos requisitos

| Req. | Hoje | Onde é concluído | Evidência final |
|---|---|---|---|
| RF01 leitura das tags | pronto | 12 (cesto real) | leitura de todos os produtos no cesto |
| RF02 total offline | pronto | 5 (continua funcionando sem rede) | teste com Wi-Fi desligado |
| RF03 lista, preço, total | pronto | 4 (dados vindos do catálogo) | preço alterado no admin aparece no carrinho |
| RF04 base local + sincronização | parcial | 3, 4, 5 | marco M1 |
| RF05 PWA + banco na nuvem | falta | 1, 9, 10, 11 | marco M3 |
| RF06 QR PIX dinâmico | só demonstração | 6, 7 | marco M2 |
| RF07 remoção manual | pronto | — | cenário do simulador |
| RF08 navegação por toque | pronto | 7, 8 (telas novas) | cenários do simulador |
| RF09 confirmação do pagamento | falta | 6, 7 | marco M2 |
| RF10 limpar sessão | parcial | 7 (após o pagamento), 8 (cancelar) | cenários + teste na placa |
| RNF01 interface legível | pronto | 8, 12 | teste com usuários |
| RNF02 ≤ 1,5 s | pronto | 5, 12 | medição |
| RNF03/RNF05 alimentação | hardware | fora do software | — |
| RNF04 filtragem | pronto | 12 | `analisar_lacunas.py` |
| RNF06 modular | parcial | 0, 2 | estrutura de pastas e módulos |
| RNF07 gaiola de Faraday | hardware | 12 | medição em `medicoes/` |
| RNF08 Wi-Fi não trava | falta | 5, 7 | teste com Wi-Fi caindo |
| RNF09 500–1000 produtos | falta | 4, 12 | teste com 1000 produtos |
| RNF10 alerta de bateria | falta | 8 | aviso abaixo de 15% (ou dependência de hardware documentada) |
