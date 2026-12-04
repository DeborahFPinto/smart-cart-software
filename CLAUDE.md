# SmartCart — guia para o Claude

Carrinho de supermercado com leitor RFID UHF (projeto da disciplina Oficina de Integração, UTFPR 2026).
Requisitos (RF01–RF10, RNF01–RNF10) em `docs/SmartCart.md`. Detalhes de ligação e uso em `README.md`.
**Repositório:** todo o software fica aqui, em `smart-cart-software`. A pasta vizinha `smart-cart` é só o site (GitHub Pages):
não criar arquivos de software lá (o projeto foi migrado de lá em 30/11/2026).
Supabase: projeto **`smart-cart-db`**, ref `inyfohkrnmkoxtohldil` (região sa-east-1), chaves novas (`sb_publishable_…`/`sb_secret_…`).
URL, chaves e senha do banco ficam em `Oficina_2/.env` (fora do repositório; nunca copiar para dentro dele nem imprimir).
O projeto antigo `igiqjcgsqpogutelbfzo` não é usado. O banco foi criado do zero em 03/12/2026: tudo é criado por migrations em `supabase/migrations/`.
Aplicar migrations: `python tools/aplicar_migrations.py --testar` (via `npx supabase db query --remote`, API de gerenciamento:
sem Docker e sem senha; a senha do `.env` foi recusada em 03/12). No CLI 3 todo comando de banco precisa de `--remote`;
escrita em projeto hospedado exige `--yes` (o CLI pede confirmação do usuário em modo agente). Ver `supabase/README.md`.
API do carrinho (Edge Functions `carrinho` e `asaas-webhook`, fases 3 e 6): `docs/API.md`; testes `npx deno test supabase/functions/testes/`,
deploy `npx supabase functions deploy carrinho asaas-webhook --use-api --yes`; de ponta a ponta `python tools/testar_api_carrinho.py`
e `python tools/testar_pagamento.py` (`--pagar` = PIX real de R$ 5,00, mínimo do Asaas).
Asaas: conta de **produção compartilhada** com outro sistema (webhook "Mensalidades": não mexer). Secrets das funções e
webhook "SmartCart" são gravados por `python tools/configurar_asaas.py` a partir do `.env` (que também tem o
`ASAAS_WEBHOOK_TOKEN` e o Wi-Fi). O CPF do cliente fixo não fica no repositório.
Plano do que falta (Supabase + Edge Functions + Asaas + PWA em Angular, contrato da API, divisão em 4 pessoas): `docs/PLANO_SOFTWARE.md`.
Ordem de implementação (fases 0–12, uma branch por fase, "Pronto quando" de cada uma): `docs/PLANO_IMPLEMENTACAO.md`;
branches e commits: `docs/FLUXO_GIT.md`. Trabalhar sempre na branch da fase, nunca direto na `main`.
Responder e comentar código em **português**; identificadores do firmware também em português (`carrinho`, `itens`, `leitura`).

## Hardware
- **ESP32-3248S035C** (Sunton, ESP32 clássico/WROOM, chip USB-serial CH340): tela ST7796 320x480 SPI
  (SCLK 14, MOSI 13, CS 15, DC 2, BL 27) + toque capacitivo **GT911** I2C (SDA 33, SCL 32, RST 25, endereço 0x5D,
  confirmado pelo `#TOUCH,I2C,5D`). LED RGB ativo em nível baixo (R 4, G 16, B 17). Botão BOOT = GPIO0.
- **YRM100 (YRM1003)**: módulo UHF RFID com antena cerâmica de 2 dBi, protocolo MagicRF M100 (frame `BB … 7E`),
  115200 baud, potência de 15 a 26 dBm (unidade 0,01 dBm: 26 dBm = `0A 28`).
- **Ligação: UART0, definitiva** (o diagrama eletrônico não muda; decisão do Gabriel em 03/12/2026; não propor UART2) (conector P1: GPIO3 = RX ← TXD do módulo; GPIO1 = TX → RXD do módulo), alimentação VIN 5 V.
  Neste modo **o USB e o módulo dividem a mesma UART**:
  - nunca use `Serial.print` no firmware; use `say()` (tela), `echo()` (linhas `#...` em ASCII, sem 0xBB e sem bytes ≥ 0x7E)
    ou, para depurar, `LOG(MODULO, ...)` → `#LOG,MODULO,texto` (chave `LOG_<MODULO>` em `config.h`; ver com `tools/monitor_carrinho.py`);
  - o PC enxerga o que o ESP **manda** ao módulo (comandos `BB 00 …` e linhas `#...`), mas não as respostas do módulo.
- Tags: Impinj H9, EPC de 96 bits (`E2004717…`). Lista em `produtos.json` (capturadas); catálogo de reserva em `catalogo_reserva.json`.

## Estado verificado em 12/11/2026 (notebook do Gabriel, Windows)
- O ESP aparece como **USB-SERIAL CH340 na COM16**. Os scripts em `tools/` usam `--porta /dev/ttyUSB0` por padrão:
  no Windows, passe `--porta COM16`.
- Firmware: `firmware/smartcart/`. Na inicialização configura região US (0x02), `RFID_POWER_DBM` (20 dBm desde 13/11) e o
  inventário contínuo (`27 22 FF FF`). Módulo: `M100 26dBm V2.01`, fw `V2.4.9`, versão **US** (na EU não lê nada).
- Gravar: o módulo em leitura contínua corrompe a gravação; quase sempre é preciso o usuário fazer USB fora →
  segurar BOOT → USB dentro → soltar. Depois: `arduino-cli upload -p COM16 --input-dir <pasta do .bin>`.
- A porta USB do notebook já travou o CH340 / desligou a porta com o módulo a 26 dBm (alimentação no limite).
- Para reiniciar o ESP pela USB: abra a porta com DTR = 0 e dê um pulso de RTS (1 → 0). Abrir a porta normalmente **não** reinicia.
- Não há g++/gcc neste Windows. Use o zig (instalado via `pip install --user ziglang`), que traz um clang:
  `CXX="python -m ziglang c++" TMPDIR="$TEMP/simtmp" bash test/sim/run_all.sh` (proto + carrinho + catálogo + api + pagamento + 14 cenários x 2 modos).
- Compilar para o ESP32 sem abrir a IDE (o arduino-cli vem dentro da Arduino IDE 2; core esp32 3.3.12 e LovyanGFX instalados):
  `"/c/Program Files/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe" compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app firmware/smartcart`
  (cerca de 2 min na primeira vez; use `--build-path` fixo para recompilar mais rápido.) Desde a fase 4 a partição é **Huge APP**
  (ajuste A6: a LittleFS do catálogo usa a partição "spiffs" de 1 MB); na Arduino IDE: *Partition Scheme* → "Huge APP (3MB No OTA/1MB SPIFFS)".
  Em 03/12/2026: fase 4 = 490 KB de programa, 45 KB de RAM global; fase 5 (com Wi-Fi/HTTPS) = 1,25 MB (39%), 74 KB; fase 7 = 1,26 MB, 80 KB.

## Estrutura
| Caminho | Papel |
|---|---|
| `firmware/smartcart/smartcart.ino` | Só `setup()`/`loop()`; inclui os módulos **nesta ordem** (um arquivo só na compilação): `yrm100_proto.h` → `carrinho.h` → `catalogo.h` → `api.h` → `pagamento.h` → `produtos.h` → `config.h` → `lcd_ui.h` (inclui `texto.h`) → `ui_carrinho.h` → `estado.h` → `log.h` → `catalogo_flash.h` → `rede.h` → `rede_wifi.h` (só com `USE_REDE 1`) → `app.h` → `rfid.h` → `comandos_usb.h` → `diagnostico.h` |
| `firmware/smartcart/config.h` | Todos os `#define` de configuração (dentro de `#ifndef`; o simulador sobrescreve com `-D`) |
| `firmware/smartcart/estado.h` | Variáveis globais: estado do módulo, estatísticas, tabela de tags do diagnóstico, `cart` |
| `firmware/smartcart/log.h` | `say`/`usb`/`echo`/`LOG` e LED |
| `firmware/smartcart/app.h` | Nome/preço das linhas (catálogo ativo), montagem de `CartView`/diagnóstico, `uiTick`, eventos do carrinho, toque, e a cola do pagamento (`pag`, pedidos de cobrança; sem Wi-Fi falha na hora) |
| `firmware/smartcart/rfid.h` | Envio/recepção, comandos do módulo, detecção do baud, inventário, presença das tags |
| `firmware/smartcart/comandos_usb.h`, `diagnostico.h` | Comandos de texto (só modo bancada/UART2); motivo do reset e sonda do touch |
| `firmware/smartcart/yrm100_proto.h` | Protocolo YRM100 (C++ puro, testado no PC) |
| `firmware/smartcart/catalogo.h` | Catálogo (C++ puro): leitor em fluxo do JSON da rota `/catalogo` (sem ArduinoJson), vetores ordenados, busca binária por EPC e id, carga tudo-ou-nada; limites 1000 produtos / 4000 tags (~101 KB) |
| `firmware/smartcart/texto.h` | `foldAscii` (tira acentos; C++ puro), usado pelo log da tela e pelos nomes do catálogo |
| `firmware/smartcart/catalogo_flash.h` | `catalogoAtivo`: carrega `/catalogo.json` da LittleFS ou a reserva (`produtos.h`); `logCatalogo()` manda `#LOG,CATALOGO` (com heap livre) no `announceReady` |
| `firmware/smartcart/api.h` | Rede sem Wi-Fi (C++ puro): `Pedido`/`Resposta` (filas loop ↔ tarefa), agenda `Periodico`, `EpcsDesconhecidos`, corpo do `/status`, erro da API, espera da reconexão |
| `firmware/smartcart/pagamento.h` | Pagamento PIX (C++ puro, fase 7): máquina de estados `OCIOSO/CRIANDO/AGUARDANDO/CANCELANDO/PAGO/EXPIRADO/ERRO`, sessão UUID v4; devolve a ação (criar/consultar/cancelar/limpar), quem executa é o `app.h`. `MODO_DEMO 1` = "Simular pagamento" |
| `firmware/smartcart/rede.h` | Lado do `loop`: pede catálogo/status a cada 5 min, trata as respostas (troca o catálogo, ícone de Wi-Fi), `redeTagDesconhecida`, linha do diagnóstico. Transporte: `USE_REDE` 1 = `rede_wifi.h`, 2 = simulador, 0 = nenhum |
| `firmware/smartcart/rede_wifi.h` | Tarefa FreeRTOS no **núcleo 0**: Wi-Fi (reconexão 1→60 s), HTTPS (`setInsecure` até a fase 8, timeout 8 s), baixa e valida o catálogo (`/catalogo.tmp` → `/catalogo.json`); cobrança `POST`/`GET`/`DELETE /cobranca` (fase 7, vai na frente da fila). Não escreve na tela/serial: log vira `R_LOG` |
| `firmware/smartcart/carrinho.h` | Lógica do carrinho (C++ puro): 1 leitura adiciona, agrupa pelo id do produto, remoção automática por ausência (`CART_AUSENCIA_MS`), +/- manual |
| `firmware/smartcart/ui_carrinho.h` | Telas de toque (lista com [-] qtd [+], detalhe, "Remover do carrinho?", finalizar, pagamento PIX, obrigado); só redesenha o que mudou |
| `firmware/smartcart/lcd_ui.h` | Configuração da LovyanGFX + tela de diagnóstico (leituras brutas, RSSI, log) |
| `firmware/smartcart/experimento_alcance.h` | Diagnóstico de alcance (só entra com `RFID_EXPERIMENTO` 1 ou 2); no PC: `tools/experimento_alcance.py` |
| `firmware/smartcart/produtos.h` | Catálogo de **reserva** (JSON da rota `/catalogo` como texto), **GERADO** por `tools/gerar_produtos_h.py` a partir de `catalogo_reserva.json` (`--baixar` pega o atual da API); não editar à mão |
| `firmware/smartcart/segredos.exemplo.h` | Modelo do `segredos.h` (Wi-Fi, URL da API, token do carrinho); o `segredos.h` real fica fora do git |
| `supabase/` | Supabase CLI (`config.jsonc`, `migrations/`, `functions/carrinho/` + `functions/testes/`, `seed.sql`). Rodar com `npx supabase ...` (sem Docker) |
| `admin/` | PWA do admin (Angular 22 + Material + supabase-js), fase 9+: `npx ng serve` / `npx ng test --watch=false` / `npx ng build`; ver `admin/README.md`. Só usa a chave **pública**. No ar em https://smartcart.169.58.102.121.nip.io (Nginx na VPS do Felipe; publicar: `VPS=root@169.58.102.121 bash tools/publicar_admin_vps.sh`; site do Nginx em `admin/deploy/`) |
| `.github/workflows/` | `testes.yml` roda `test/sim/run_all.sh` (g++ no Ubuntu), os testes Deno das funções e o teste + build do admin a cada push |
| `tools/*.py` | PC ↔ ESP pela serial: `capturar_tags`, `medir_rssi` (linhas `#R`), `monitor_carrinho`; `analisar_lacunas` (offline: escolhe `CART_AUSENCIA_MS` a partir de um CSV); Supabase/Asaas: `aplicar_migrations`, `novo_carrinho`, `testar_api_carrinho`, `configurar_asaas`, `testar_pagamento` |
| `test/` | Testes do protocolo e do carrinho + simulador que compila o `.ino` real contra shims de Arduino/LovyanGFX |
| `medicoes/` | CSVs de RSSI de 03/11/2026 (15 e 18 dBm) e logs de alcance/potência de 13/11/2026 |
| `docs/` | Proposta (`SmartCart.md`), plano (`PLANO_SOFTWARE.md`), fases (`PLANO_IMPLEMENTACAO.md`), git (`FLUXO_GIT.md`), manuais em PDF |

A versão antiga (só leitura de tags, 20 dBm) está no histórico do git: commit `21f0901`.
`build/`, `__pycache__/`, `.env` e `segredos.h` ficam fora do git (`.gitignore`).

## Decisões de produto (12/11/2026, Gabriel)
- **Sem filtro de RSSI**: uma única leitura adiciona o produto. O Gabriel pediu "potência máxima", mas a medição de
  13/11 mostrou que acima de 20 dBm o módulo lê MENOS (alimentação pela USB não aguenta) -> padrão 20 dBm até
  testarem com power bank. Detalhes e tabela no README ("Alcance e potência"); diagnóstico: `RFID_EXPERIMENTO` 1/2.
- Não existe mais "encostar na antena para remover" (nem botão BOOT). Remoção = automática por ausência ou manual na tela ([-] em qtd 1 → "Sim").
- Tags do mesmo produto (mesmo id de produto no catálogo) agrupam numa linha com quantidade.
- **Preço mínimo de produto: R$ 5,00** (decisão do Gabriel em 03/12/2026). O Asaas recusa PIX abaixo de R$ 5,00; com
  todo produto custando pelo menos isso, qualquer compra (até de 1 item) consegue ser paga. Vale para cadastro no admin,
  `seed.sql` e testes; o banco garante com `check (preco >= 500)` (migration `preco_minimo`) e o formulário do admin também.
  A função `carrinho` também recusa compra abaixo de R$ 5,00 (`409`), como segunda barreira.
- Remoção automática: **10 s** sem leitura (decisão do Gabriel em 26/11/2026; os testes do simulador fixam 7 s via -D).
  Gravado na placa e conferido em 03/12/2026 (fase 2).
- Removido à mão / pago mas ainda lido: a tag fica ignorada até sumir por `CART_AUSENCIA_MS` (senão voltaria na hora).

## Próxima fase (decidida em 26/11/2026; nada implementado ainda)
- Supabase (PostgreSQL + Edge Functions) e Asaas em **produção** (decisão do Gabriel em 03/12/2026: PIX real, testar com valores baixos).
- PWA do admin em **Angular** + Angular Material + supabase-js + `@angular/pwa`, em `admin/`, hospedado na VPS do Felipe (Nginx, https://smartcart.169.58.102.121.nip.io; trocado da Vercel em 03/12/2026).
  Precisa ser PWA (RF05). Componentes standalone + signals e `async/await`; RxJS só o mínimo.
- Robô no GitHub Actions faz uma consulta só de leitura a cada 2 dias, para o Supabase Free não pausar.
- A chave do Asaas e a `service_role` ficam só nas Edge Functions: nunca no firmware, no PWA nem no git.
- O contrato da API está na seção 4 do plano; se ele mudar, atualizar o plano também.

## Regras do código
- `carrinho.h`, `catalogo.h`, `api.h`, `pagamento.h`, `texto.h` e `yrm100_proto.h` não podem depender do Arduino (são compilados no PC).
- A tarefa de rede (núcleo 0) nunca chama `say`/`echo`/`LOG` nem mexe em `catalogoAtivo`/tela: tudo passa pelas filas (`api::Resposta`).
- Arduino IDE gera protótipos automáticos: tipos usados em assinaturas precisam ser declarados **antes da 1ª função** do `.ino`.
- As fontes da tela (FreeSans e Font2/Font4) só têm ASCII: textos de tela **sem acento** (o log passa por `foldAscii`).
- Os `#define` de configuração ficam em `config.h` dentro de `#ifndef` (o simulador sobrescreve com `-D`).
  Função nova num `.h` do firmware só pode usar o que vem antes na ordem de inclusão (ou declarar o protótipo antes).
  Cuidado com nomes: um `#define` em `config.h` substitui também `carrinho::NOME` (por isso existe `DIAG_MAX_TAGS`).
- Ao mudar o comportamento, atualizar o cenário correspondente em `test/sim/sim_test.cpp` e o `README.md`.

## Gravação (Arduino IDE, placa "ESP32 Dev Module", porta COM16)
O módulo em inventário contínuo transmite sem parar na RX do ESP e atrapalha a gravação ("Serial data stream stopped").
Desligue o fio TXD do módulo (ou segure BOOT ao conectar o USB), grave e depois religue e dê reset.
Feche qualquer monitor/script que esteja usando a COM16 antes de gravar.
