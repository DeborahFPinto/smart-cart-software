# SmartCart — Plano de software (o que falta, arquitetura e divisão da equipe)

Versão de 26/11/2026. Base: proposta (`docs/SmartCart.md`, RF01–RF10 e RNF01–RNF10) e o firmware atual (`yrm100_teste/`).
Princípio: **o mais simples que atende aos requisitos**. Cada parte tem um dono e conversa com as outras só por um
contrato (seção 4). Assim, cada um consegue trabalhar sem esperar o outro.

---

## 1. Onde estamos

### Já funciona (firmware do carrinho, testado na placa)
| Item | Requisito |
|---|---|
| Leitura das tags H9 pelo YRM100 (UART, região US, 20 dBm, inventário contínuo) | RF01 |
| Carrinho virtual: 1 leitura adiciona, tags do mesmo produto viram 1 linha com quantidade | RF01, RF02, RNF04 |
| Remoção automática (tag 10 s sem leitura) e manual ([−] com qtd 1 → "Sim") | RF02, RF07 |
| Tela de toque: lista com [−] qtd [+], detalhe do item, rolagem, total, Finalizar | RF03, RF08, RNF01 |
| QR de **demonstração** e "Simular pagamento" que esvazia o carrinho | RF06/RF09/RF10 (só a tela) |
| Base de produtos **provisória**: `produtos.json` → `produtos.h` (compilada junto com o firmware) | RF04 (parcial) |
| Testes no PC (protocolo, carrinho, simulador com 8 cenários) e ferramentas de medição (`tools/`) | RNF06 |

### O que falta (resumo)
1. **Banco de dados na nuvem** (produtos, tags, vendas, estoque) — não existe.
2. **Backend** que gera a cobrança PIX (Asaas) e recebe a confirmação do pagamento — não existe.
3. **Wi-Fi no carrinho**: baixar o catálogo para a flash e conversar com o backend — não existe.
4. **Pagamento real no carrinho**: QR PIX de verdade, esperar a confirmação, tela de sucesso — só há a demonstração.
5. **PWA do administrador** (produtos, tags, estoque, vendas, métricas) — não existe.
6. **Bateria**: medir e avisar abaixo de 15% — não existe (depende do hardware de alimentação).
7. Ajustes no firmware: cancelar compra (RF10), ícone de Wi-Fi. (A ligação do módulo continua na UART0: o diagrama
   eletrônico é definitivo.)

### Rastreabilidade dos requisitos

**Prontos**
| Req. | Situação | Observação |
|---|---|---|
| RF01 leitura das tags | ✅ pronto | validar no cesto metálico |
| RF02 total soma/subtrai offline | ✅ pronto | — |
| RF03 lista, preço, total | ✅ pronto | os nomes e preços passam a vir do banco junto com o RF04 |
| RF07 remoção manual | ✅ pronto | — |
| RF08 navegação por toque | ✅ pronto | as telas novas (pagamento, erro de rede) entram com RF06, RF09, RF10 e RNF10 |
| RNF01 interface legível | ✅ pronto | revisar com usuários |
| RNF02 atualização ≤ 1,5 s | ✅ pronto (imediato) | medir no carrinho real |
| RNF04 filtragem de leituras | ✅ pronto | — |

**Em aberto**
| Req. | Situação | Falta | Dono |
|---|---|---|---|
| RF04 base local + sincronização | 🟡 parcial | LittleFS + download do catálogo a cada 5 min | P1 + P2 + P3 |
| RF05 PWA admin + banco na nuvem | ❌ falta | tudo | P3 (banco) + P4 (PWA) |
| RF06 QR PIX dinâmico | 🟡 só demo | cobrança real no Asaas | P2 |
| RF09 confirmação do pagamento | ❌ falta | webhook Asaas → banco → carrinho | P2 |
| RF10 limpar sessão | 🟡 parcial | botão "Cancelar compra" | P1 |
| RNF03/05 bateria 8 h, proteção | hardware | software só mede (RNF10) | — |
| RNF06 software modular | 🟡 parcial | separar o `.ino` em módulos (seção 5.1) | P1 |
| RNF07 gaiola de Faraday | hardware/teste | potência ajustável já existe | — |
| RNF08 Wi-Fi não trava o carrinho | ❌ falta | rede numa tarefa separada | P2 |
| RNF09 500–1000 produtos na flash | ❌ falta | catálogo em LittleFS | P1 |
| RNF10 alerta de bateria | ❌ falta | leitura do ADC + aviso na tela | P1 |

---

## 2. Decisões de tecnologia

| Parte | Escolha | Por quê |
|---|---|---|
| Banco + backend | **Supabase** (plano Free) | PostgreSQL **relacional** (é o que a proposta pede no RF04 e casa com a disciplina de Banco de Dados), API REST automática, login pronto para o admin e **Edge Functions no plano gratuito** |
| Funções do backend | **Supabase Edge Functions** (TypeScript/Deno) | Guardam a chave do Asaas longe do carrinho e do navegador; recebem o webhook |
| Pagamento | **Asaas** (conta de **produção**, decisão de 03/12/2026) | Gera a cobrança PIX com QR dinâmico e avisa por webhook quando foi paga |
| PWA admin | **Angular + Angular Material + supabase-js + `@angular/pwa`**, hospedado na **VPS do Felipe** (Nginx + HTTPS; era Vercel, trocado em 03/12/2026) | Decisão do grupo (26/11/2026). Componentes prontos (tabelas, formulários, diálogos), PWA gerado por um comando, estrutura organizada, deploy automático pelo GitHub |
| Firmware | Arduino (core esp32 3.x) + LovyanGFX (já usados) + **LittleFS**, `HTTPClient`/`WiFiClientSecure`; JSON do catálogo com leitor em fluxo próprio (`catalogo.h`, fase 4: sem ArduinoJson, por causa da RAM) | Tudo já vem no core |

**Por que não o Firebase:** no plano gratuito (Spark), as Cloud Functions não estão disponíveis; precisaria do plano
Blaze (pago por uso, com cartão cadastrado). Sem funções, a chave do Asaas teria que ficar no carrinho ou no navegador,
o que não pode. O Firestore também não é relacional.

**Cuidados com o plano gratuito do Supabase:**
- **O projeto pausa após 7 dias sem nenhuma requisição ao banco.** O carrinho ligado já mantém o projeto ativo, mas ele
  passa a maior parte do tempo desligado. Por isso haverá um **"robô de manter acordado"** (seção 5.3): a cada 2 dias,
  um agendamento gratuito do GitHub Actions faz uma consulta que só lê (não muda nada no banco). Antes de cada
  apresentação, confiram mesmo assim no painel que o projeto está ativo.
- 500 MB de banco e 500 mil chamadas de Edge Functions por mês: sobra muito para o projeto.
- Não há backup diário no plano Free. Versionem o esquema em `supabase/migrations/` e exportem os dados de vez em quando.

**Asaas:**
- **Decisão (03/12/2026): usar direto a conta de produção** (o sandbox foi descartado). Consequências: todo teste de
  pagamento é um PIX real; usem produtos de teste com preço baixo (o Asaas exige **no mínimo R$ 5,00** por cobrança) e lembrem que
  cada PIX recebido paga tarifa. A chave dá acesso a uma conta real: só nos *secrets*, nunca em chat, git ou terminal compartilhado.
- Em produção, a tarifa do PIX recebido é cobrada por transação paga. O site anunciava R$ 0,99 nos 3 primeiros meses e
  depois R$ 1,99; confiram na conta antes de usar.
- **A chave da API nunca vai para o firmware, para o PWA nem para o git.** Ela fica só nos *secrets* da Edge Function.

---

## 3. Arquitetura geral

```mermaid
flowchart LR
  subgraph Carrinho["Carrinho (ESP32)"]
    RFID[YRM100 / RFID] --> CART[carrinho.h<br/>lógica]
    CART --> UI[Tela de toque]
    CAT[(Catálogo<br/>LittleFS)] --> CART
    NET[Tarefa de rede<br/>núcleo 0]
  end
  subgraph Supabase
    FN1[Edge Function<br/>carrinho]
    FN2[Edge Function<br/>asaas-webhook]
    DB[(PostgreSQL)]
    AUTH[Auth]
  end
  ASAAS[Asaas<br/>API PIX]
  PWA[PWA admin<br/>navegador/celular]
  CLIENTE[App do banco<br/>do cliente]

  NET -- "HTTPS + token do carrinho" --> FN1
  FN1 --> DB
  FN1 -- "cria cobrança / QR" --> ASAAS
  ASAAS -- "webhook: pago" --> FN2
  FN2 --> DB
  PWA -- "supabase-js (login)" --> AUTH
  PWA --> DB
  CLIENTE -- "paga o QR" --> ASAAS
```

Regras que simplificam tudo:
- **O carrinho só fala com uma Edge Function** (`carrinho`). Ele não conhece o banco nem o Asaas.
- **O PWA só fala com o Supabase** (tabelas, com login). Ele não chama o Asaas.
- **Só as Edge Functions têm as chaves secretas** (Asaas e `service_role` do Supabase).
- **O carrinho funciona sem internet** (RNF08): lê tags, soma e mostra tudo com o catálogo da flash. A internet só é
  necessária para atualizar o catálogo e para pagar.
- **Quem calcula o valor cobrado é o servidor**, a partir dos preços do banco. O carrinho envia só os itens e as quantidades.

### Fluxo de pagamento (RF06, RF09, RF10)
```mermaid
sequenceDiagram
  participant C as Carrinho
  participant F as Edge Function carrinho
  participant A as Asaas
  participant W as Edge Function asaas-webhook
  participant B as Banco
  C->>F: POST /cobranca {sessao, itens}
  F->>B: calcula total com os preços do banco, cria venda "aguardando"
  F->>A: cria cobrança PIX + busca o QR (payload)
  F-->>C: {venda_id, valor, pix_payload}
  Note over C: desenha o QR na tela (carrinho congelado)
  loop a cada 3 s
    C->>F: GET /cobranca/{venda_id}
    F-->>C: {status: "aguardando"}
  end
  A->>W: webhook PAYMENT_RECEIVED
  W->>B: venda = "pago" (trigger baixa o estoque)
  C->>F: GET /cobranca/{venda_id}
  F-->>C: {status: "pago"}
  Note over C: tela "Pagamento aprovado", limpa o carrinho
```

O carrinho **consulta o status** a cada 3 s, em vez de receber um aviso. Manter um canal aberto (Realtime/websocket) no
ESP32 é muito mais complicado e não traz ganho perceptível para o cliente.

---

## 4. Contrato entre as partes (definir na 1ª semana e não mudar sem avisar)

### 4.1 API do carrinho — Edge Function `carrinho`
Base: `https://<projeto>.supabase.co/functions/v1/carrinho`. Todas as chamadas levam só
`x-carrinho-token: <token deste carrinho>`: a função roda com `verify_jwt = false` (ajuste A2, fase 3), então o
`Authorization: Bearer` não é necessário. O token é conferido na tabela `carrinhos` (o banco guarda só o SHA-256).
Exemplos de `curl` e respostas reais: [`docs/API.md`](API.md).

| Rota | Para quê | Corpo / resposta |
|---|---|---|
| `GET /catalogo?versao=N` | Baixar produtos e tags (RF04) | Se `N` é a versão atual: `304`. Senão: `{"versao": 42, "produtos": [{"id": 7, "nome": "Leite 1L", "preco": 549}], "tags": [{"epc": "E2004717...", "produto": 7}]}` (preço em centavos) |
| `POST /status` | Batimento a cada 5 min: bateria, versão do firmware, tags lidas que não estão cadastradas | `{"bateria": 82, "fw": "1.3.0", "tags_desconhecidas": ["E200..."]}` → `{"ok": true}` |
| `POST /cobranca` | Criar a cobrança PIX (RF06) | `{"sessao": "uuid", "itens": [{"produto": 7, "qtd": 2}]}` → `{"venda_id": "uuid", "valor": 1098, "status": "aguardando", "pix_payload": "00020126...", "expira_em": "..."}`. A mesma `sessao` devolve a mesma venda (assim, repetir o envio não cria duas cobranças). Mínimo R$ 5,00 (regra do Asaas); o QR vale 15 min |
| `GET /cobranca/{venda_id}` | Saber se já pagou (RF09) | `{"status": "aguardando" \| "pago" \| "cancelado" \| "expirado"}` |
| `DELETE /cobranca/{venda_id}` | Cliente desistiu ou o carrinho mudou | `{"status": "cancelado"}`; se já pago: `409` com `{"erro": "venda ja paga", "status": "pago"}` |

Erros: `401` (token inválido), `400` (pedido mal formado), `404` (rota inexistente), `405` (método errado), `409` (produto inativo, abaixo de R$ 5,00, venda já paga), `502` (o Asaas falhou; usar outra sessão).
O corpo do erro é sempre `{"erro": "mensagem curta sem acento"}`, para o carrinho poder mostrar na tela.

### 4.2 Banco de dados (PostgreSQL / Supabase)
```sql
create table produtos (
  id            bigint generated always as identity primary key,
  sku           text unique not null,
  nome          text not null,              -- até 30 caracteres (cabe na tela)
  preco         integer not null check (preco >= 0),   -- centavos; REGRA: produto à venda custa no mínimo 500 (R$ 5,00, mínimo do PIX no Asaas)
  estoque       integer not null default 0,
  ativo         boolean not null default true,
  atualizado_em timestamptz not null default now()
);
create table tags (
  epc        text primary key,              -- hexadecimal maiúsculo, ex. E2004717D9B06426E1820113
  produto_id bigint not null references produtos(id),
  criado_em  timestamptz not null default now()
);
create table carrinhos (
  id            text primary key,           -- "carrinho-01"
  token_hash    text not null,
  ultimo_contato timestamptz,
  bateria       integer,
  fw            text
);
create table tags_desconhecidas (           -- lidas por algum carrinho e ainda sem produto
  epc text primary key, carrinho_id text references carrinhos(id), visto_em timestamptz default now()
);
create table vendas (
  id               uuid primary key default gen_random_uuid(),
  sessao           uuid unique not null,     -- gerada pelo carrinho (idempotência)
  carrinho_id      text not null references carrinhos(id),
  status           text not null default 'aguardando'
                   check (status in ('aguardando','pago','cancelado','expirado')),
  total            integer not null,         -- centavos
  asaas_payment_id text unique,
  pix_payload      text,
  criado_em        timestamptz not null default now(),
  pago_em          timestamptz
);
create table venda_itens (
  venda_id   uuid references vendas(id) on delete cascade,
  produto_id bigint references produtos(id),
  qtd        integer not null check (qtd > 0),
  preco_unit integer not null,              -- preço no momento da venda
  primary key (venda_id, produto_id)
);
create table catalogo (id int primary key default 1 check (id = 1), versao bigint not null default 1);
```
- **Versão do catálogo:** um *trigger* em `produtos` e `tags` faz `versao = versao + 1` a cada mudança. O carrinho só
  baixa o catálogo quando a versão muda.
- **Estoque:** um *trigger* em `vendas`, quando o status vira `pago`, subtrai as quantidades de `venda_itens`.
- **Métricas (para o PWA):** *views* `vendas_por_dia` (data, nº de vendas, faturamento, ticket médio) e
  `produtos_mais_vendidos`.
- **Segurança (RLS):** RLS ligado em todas as tabelas. Usuário autenticado (o admin) pode tudo; anônimo, nada.
  **Desliguem o cadastro público** no Supabase Auth e criem as contas dos admins à mão. As Edge Functions usam a
  `service_role` e por isso passam por cima do RLS.

### 4.3 Asaas (usado só dentro das Edge Functions)
- Base do sandbox: `https://api-sandbox.asaas.com/v3` (confirmar na documentação; há páginas com outra URL). Em produção:
  `https://api.asaas.com/v3`. Cabeçalhos: `access_token: <chave>` e **`User-Agent`** (obrigatório nas contas novas).
- **A conta é compartilhada** com outro sistema (webhook "Mensalidades" e cobranças dele): não mexer no que não é nosso.
- Cobrança mínima: **R$ 5,00** (o Asaas recusa menos; a função responde `409` antes).
- Uma vez só: criar um cliente fixo "Consumidor SmartCart" (`POST /customers`, com nome e CPF) e guardar o `id` dele num
  *secret* (`ASAAS_CLIENTE_ID`). Assim o cliente da loja não precisa digitar nada.
- Para cada compra: `POST /payments` com `billingType: "PIX"`, `value`, `dueDate` = hoje e `externalReference` = id da
  venda. Depois, `GET /payments/{id}/pixQrCode`, que devolve `payload` (o "copia e cola", é isso que vira o QR) e
  `expirationDate`. O GET precisa ir **sem corpo**, senão o Asaas pode responder 403.
- Cliente fixo, secrets e webhook são preparados por `python tools/configurar_asaas.py` (fase 6; roda de novo sem duplicar).
- Webhook: cadastrar a URL de `asaas-webhook` (o script acima faz isso, webhook "SmartCart"), com um **token próprio** (32 a 255 caracteres, diferente da chave
  da API). A função confere o cabeçalho `asaas-access-token`. Ela trata `PAYMENT_RECEIVED` e `PAYMENT_CONFIRMED`, acha a
  venda pelo id da cobrança (`asaas_payment_id`) e marca como paga. Precisa ser **idempotente**: o mesmo evento pode chegar duas vezes.
- A conta precisa ter uma chave PIX cadastrada **antes** de gerar os QR. Para testar, paga-se de verdade com o app do banco.

---

## 5. Cada área em detalhe

### 5.1 Firmware do carrinho (ESP32)
**O que já existe** está no README. **O que falta:**

1. **Organizar em módulos** (RNF06), com a pasta renomeada para `firmware/smartcart/`:
   ```
   smartcart.ino     setup()/loop(): só liga os módulos
   config.h          pinos, tempos, potência (o que hoje está no topo do .ino)
   segredos.h        Wi-Fi, URL, token do carrinho (FORA do git; no git vai um segredos.exemplo.h)
   yrm100_proto.h    (pronto)   rfid.h  polling e estado do módulo (sai do .ino)
   carrinho.h        (pronto)   catalogo.h  catálogo na LittleFS + busca por EPC
   rede.h            tarefa de rede e fila de pedidos   api.h  monta/lê o JSON do contrato (seção 4.1)
   pagamento.h       máquina de estados da cobrança   energia.h  bateria
   ui_carrinho.h, lcd_ui.h   (prontos, + telas novas)
   ```
2. **Catálogo local** (RF04, RNF09): o arquivo `/catalogo.json` fica na LittleFS. Na inicialização, ele é lido para um
   vetor em RAM ordenado por EPC, e a busca é binária. Mil produtos ocupam ~60 KB, e hoje sobram ~280 KB de RAM. Se não
   houver arquivo (primeira vez), usa-se o `produtos.h` atual como reserva.
3. **Tela de pagamento** (RF06/RF09): QR desenhado a partir do `pix_payload` com `tft.qrcode()` (já usado na
   demonstração), o valor, "Aguardando pagamento..." e o botão **Cancelar**. Durante o pagamento **o carrinho fica
   congelado**: se uma tag entrar ou sair, a cobrança é cancelada e o cliente finaliza de novo (assim o valor cobrado
   nunca difere do carrinho).
4. **Telas e avisos novos:** ícone de Wi-Fi no topo, "Sem conexao — tente de novo" no pagamento, aviso de bateria
   (RNF10) e botão **Cancelar compra** (RF10, com confirmação).
5. **Bateria** (RNF10): ler a tensão por um divisor resistivo num pino de ADC, com média de várias leituras, e converter
   para % por uma tabela. O pino e a forma de medir dependem do hardware de alimentação escolhido; um power bank comum
   **não informa a carga**, então combinar com quem cuida da alimentação.
6. **A ligação do módulo fica na UART0** (GPIO3/GPIO1, conector P1), como no diagrama eletrônico (decisão de 03/12/2026).
   Consequência: a USB continua dividida com o módulo. Depurar a rede e o pagamento só com linhas `#LOG,...` (via
   `echo()`) e com a tela de diagnóstico; gravar continua pedindo o procedimento do BOOT.
7. **Validar no carrinho real:** remoção automática de 10 s com `tools/analisar_lacunas.py`, tags fora do cesto (RNF07)
   e o tempo de resposta (RNF02).

### 5.2 Rede no carrinho (ESP32)
- **Tudo que é rede roda numa tarefa FreeRTOS própria no núcleo 0** (RNF08). O `loop()` (RFID + tela, núcleo 1) **nunca
  espera a rede**: ele põe um pedido numa fila (`xQueueSend`) e, a cada volta, verifica se chegou resposta. Uma chamada
  HTTPS leva 1–2 s e travaria a tela.
- Wi-Fi: SSID e senha em `segredos.h`. Reconexão automática com espera crescente (1, 2, 4… até 60 s).
- HTTPS com `WiFiClientSecure`. Para o protótipo, `setInsecure()` serve. Para a entrega, colocar o certificado raiz do
  Supabase com `setCACert()`.
- O que a tarefa faz: `GET /catalogo` na inicialização e a cada 5 min (o "X segundos" do RF04), salvando na LittleFS
  **só se a versão mudou** (gravar num arquivo temporário e depois renomear, para não corromper se a energia cair);
  `POST /status` a cada 5 min; e os pedidos de pagamento quando a tela pede.
- `api.h` (montar e ler o JSON) deve ser C++ puro, sem Arduino, para ser testado no PC como já é feito com `carrinho.h`.

### 5.3 Backend (Supabase: banco + Edge Functions)
- Tudo versionado no repositório com o **Supabase CLI**: `supabase/migrations/*.sql` (tabelas, triggers, views, RLS) e
  `supabase/functions/carrinho/`, `supabase/functions/asaas-webhook/`. `supabase functions deploy` publica.
- `carrinho/index.ts`: roteia por método e caminho, confere `x-carrinho-token`, valida a entrada e acessa o banco com o
  cliente `service_role`. Em `/cobranca`: buscar os preços no banco, recusar produto inativo ou sem preço, criar a venda,
  chamar o Asaas e salvar o `asaas_payment_id` e o `pix_payload`.
- `asaas-webhook/index.ts`: confere o token, trata só os eventos de pagamento e responde `200` rápido (o Asaas reenvia
  se não receber 200).
- *Secrets* (`supabase secrets set`): `ASAAS_API_KEY`, `ASAAS_BASE_URL`, `ASAAS_CLIENTE_ID`, `ASAAS_WEBHOOK_TOKEN`.
- **Robô para o projeto não pausar** (plano Free pausa após 7 dias sem requisição ao banco):
  1. Na migration, uma função só de leitura que o anônimo pode chamar:
     ```sql
     create function ping() returns timestamptz language sql stable as $$ select now() $$;
     grant execute on function ping() to anon;
     ```
  2. Um workflow agendado no repositório, `.github/workflows/supabase-acordado.yml`. Ele chama a função a cada 2 dias,
     bem antes do limite de 7, e também pode ser disparado à mão na aba Actions:
     ```yaml
     name: Supabase acordado
     on:
       schedule: [{cron: "0 12 */2 * *"}]   # 12h UTC, a cada 2 dias
       workflow_dispatch: {}
     jobs:
       ping:
         runs-on: ubuntu-latest
         steps:
           - run: |
               curl -fsS -X POST "${{ secrets.SUPABASE_URL }}/rest/v1/rpc/ping" \
                 -H "apikey: ${{ secrets.SUPABASE_ANON_KEY }}" \
                 -H "Authorization: Bearer ${{ secrets.SUPABASE_ANON_KEY }}"
     ```
  3. Cadastrar `SUPABASE_URL` e `SUPABASE_ANON_KEY` em *Settings → Secrets and variables → Actions* do repositório.
  - Cuidados: em repositório público, o GitHub **desativa os agendamentos depois de 60 dias sem nenhuma atividade no repositório** (ele avisa por e-mail;
    basta reativar na aba Actions), e o horário do cron pode atrasar alguns minutos. Se o `curl` falhar, o workflow
    fica vermelho e o GitHub manda e-mail: é o aviso de que algo está errado.
- **Dados de teste:** um `seed.sql` com os 11 EPCs que já estão em `produtos.json` ligados a produtos fictícios com preço.
- Testar as funções com `curl` ou Postman antes de integrar com o carrinho. Deixar uma coleção de exemplos em `docs/`.

### 5.4 PWA do administrador
Telas (todas exigem login):
| Tela | O que faz | Requisito |
|---|---|---|
| Login | e-mail e senha (Supabase Auth) | — |
| Produtos | listar, buscar, criar, editar (nome, preço, estoque, ativo) | RF05 |
| Tags | lista de EPC → produto; **"Tags lidas e não cadastradas"** (vêm dos carrinhos): escolher o produto e salvar | RF05 |
| Vendas | lista com status, valor, data; detalhe com os itens | RF05 |
| Painel | faturamento do dia e da semana, nº de vendas, ticket médio, produtos mais vendidos (gráfico) | RF05 |
| Carrinhos | online/offline (último contato), bateria, versão do firmware | apoio |

- **Fluxo de cadastro de tag sem cabo USB:** o admin passa a etiqueta nova perto de um carrinho. O carrinho envia o EPC em
  `tags_desconhecidas`, e ele aparece no PWA para ser associado a um produto. O `tools/capturar_tags.py` continua como
  alternativa.

**Como implementar (Angular):**
- Criar o projeto com `ng new admin --routing --style=css` (pasta `admin/` no repositório). Usar **componentes standalone**
  e **signals**, que são o padrão das versões atuais e dispensam `NgModule`.
- **Simplificar ao máximo:** o `supabase-js` já trabalha com `async/await`. Usem isso nos serviços e guardem os dados em
  *signals*; **não é preciso aprender RxJS** além do mínimo que o Angular expõe.
- **Interface:** `ng add @angular/material`. `mat-table` + `mat-paginator` + `mat-sort` nas listas, `mat-form-field` nos
  formulários, `mat-dialog` para criar/editar e `mat-snack-bar` para avisos. Gráfico do painel com **ng2-charts**
  (Chart.js).
- **PWA:** `ng add @angular/pwa` cria o `manifest.webmanifest`, os ícones e o service worker (`ngsw-config.json`). Trocar
  os ícones pelos do SmartCart. Não precisa funcionar offline; basta abrir rápido e "instalar" no celular.
- **Supabase:** criar o cliente **uma única vez** num serviço (`SupabaseService`, `providedIn: 'root'`); as outras partes
  injetam esse serviço. Um *guard* de rota (`authGuard`) manda para o login quem não tiver sessão.
- Estrutura sugerida:
  ```
  admin/src/app/
    core/        supabase.service.ts, auth.service.ts, auth.guard.ts
    paginas/     login/, produtos/, tags/, vendas/, painel/, carrinhos/   (um componente por tela)
    app.routes.ts
  admin/src/environments/environment.ts   (supabaseUrl e supabaseAnonKey)
  ```
- **Deploy:** arquivos do `ng build` servidos pelo Nginx da VPS do Felipe (`admin/deploy/nginx-smartcart.conf`,
  publicar com `tools/publicar_admin_vps.sh`). Como é um app de página única, o servidor redireciona todas as rotas para
  `index.html` (senão atualizar a página em `/produtos` dá 404). O `vercel.json` faz o mesmo, se um dia voltarem à Vercel.
- A URL do Supabase e a chave `anon` podem ficar no `environment.ts`; quem protege os dados é o RLS. **Nunca** colocar a
  `service_role` no front.
- Ponto de atenção: o Angular tem curva de aprendizado maior (TypeScript, componentes, injeção de dependência). Comecem
  pela tela de **Produtos** de ponta a ponta (login → listar → criar) e copiem o mesmo molde para as outras telas.

---

## 6. Divisão sugerida (4 pessoas)

| Pessoa | Área | Entrega principal |
|---|---|---|
| **Pessoa 1 — Firmware do carrinho** | 5.1 | Firmware modular; catálogo na LittleFS; telas de pagamento, erro de rede, bateria e cancelar compra; log de depuração; validação no carrinho real |
| **Pessoa 2 — Pagamento e rede** | 5.2 + função `/cobranca` + `asaas-webhook` + 4.3 | Tarefa de rede no ESP32 (`rede.h`, `api.h`); integração com o Asaas (produção); Edge Functions de cobrança e webhook; pagamento funcionando de ponta a ponta |
| **Pessoa 3 — Banco de dados e API do catálogo** | 4.2 + 5.3 (rotas `/catalogo` e `/status`) | Projeto Supabase; esquema, triggers, views e RLS em migrations; seed; robô que impede a pausa; rotas `/catalogo` e `/status`; documentação da API com exemplos `curl` |
| **Pessoa 4 — PWA do administrador** | 5.4 | App Angular (PWA) publicado na VPS com login, produtos, tags (inclusive as desconhecidas), vendas, painel e carrinhos |

- Sugestão: a Pessoa 1 fica com quem já vem mexendo no firmware e no hardware.
- As Pessoas 2 e 3 fecham juntas o contrato (seção 4) na 1ª semana e revisam o código uma da outra (as duas escrevem
  Edge Functions).
- A Pessoa 4 pode começar no 1º dia direto nas tabelas, com dados do seed, sem esperar ninguém.

### Etapas
| Etapa | O que fica pronto | Quem |
|---|---|---|
| **0 — Combinar** (1ª semana) | Contrato da seção 4 revisado por todos; projeto Supabase criado e chave do Asaas nos secrets; estrutura de pastas (`firmware/`, `supabase/`, `admin/`) | todos |
| **1 — Cada um no seu, com dados falsos** | Esquema + seed + robô de manter acordado (P3); cobrança PIX criada via `curl` (P2); CRUD de produtos no PWA (P4); firmware modular + LittleFS lendo um `catalogo.json` copiado à mão (P1) | cada um |
| **2 — Catálogo integrado** | Produto cadastrado no PWA aparece no carrinho em até 5 min | P1 + P2 + P3 + P4 |
| **3 — Pagamento de ponta a ponta** | Finalizar → QR → pagar com PIX real → "Pagamento aprovado" → venda paga no PWA e estoque baixado | P1 + P2 (P3 apoia) |
| **4 — Fechamento** | Painel de métricas, tags desconhecidas, bateria, cancelar compra, testes no carrinho real, roteiro da demonstração | todos |

### Definição de pronto (para todas as áreas)
- Funciona na placa, no navegador ou no `curl`, conforme a área, e não só "compila".
- Nenhuma chave secreta no git (`segredos.h`, `.env` e chaves do Asaas no `.gitignore`).
- O README da área diz como rodar e testar.
- Mudou o contrato (seção 4)? Avisar no grupo **antes** e atualizar este documento.

---

## 7. Fora do escopo de software (registrar, mas não neste plano)
Alimentação e autonomia de 8 h (RNF03/RNF05), teste com power bank para voltar a 24–26 dBm, case impresso em 3D e
blindagem do cesto (RNF07). O firmware já tem os pontos de ajuste (potência, firmware de diagnóstico
`RFID_EXPERIMENTO`) para quando esses testes acontecerem.

## Referências
- Supabase — preços e limites do plano Free: https://supabase.com/pricing
- Firebase — planos (Cloud Functions só no Blaze): https://firebase.google.com/docs/projects/billing/firebase-pricing-plans
- Asaas — cobranças via Pix / QR Code dinâmico: https://docs.asaas.com/docs/cobrancas-via-pix
- Asaas — obter QR Code de uma cobrança: https://docs.asaas.com/reference/obter-qr-code-para-pagamentos-via-pix
- Asaas — eventos de webhook de cobranças: https://docs.asaas.com/docs/webhook-para-cobrancas
- Asaas — sandbox: https://docs.asaas.com/docs/sandbox-1
- Asaas — preços e taxas: https://www.asaas.com/precos-e-taxas
