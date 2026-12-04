# API do carrinho (Edge Functions `carrinho` e `asaas-webhook`)

Contrato completo: seção 4.1 do [`PLANO_SOFTWARE.md`](PLANO_SOFTWARE.md). Código: `supabase/functions/carrinho/`.

- **Base:** `https://inyfohkrnmkoxtohldil.supabase.co/functions/v1/carrinho`
- **Autenticação:** só o cabeçalho `x-carrinho-token: <token do carrinho>`. O token fica em
  `firmware/smartcart/segredos.h` (gerado por `tools/novo_carrinho.py`, fora do git); o banco guarda só o SHA-256.
  A função roda com `verify_jwt = false`, então **não** precisa de `Authorization: Bearer`.
- **Erros:** sempre `{"erro": "mensagem curta sem acento"}`, para o carrinho poder mostrar na tela.

| Status | Quando |
|---|---|
| `400` | pedido mal formado (JSON inválido, `versao` não numérica, `bateria` fora de 0–100...) |
| `401` | `token ausente` ou `token invalido` |
| `404` | rota inexistente ou venda que não é deste carrinho |
| `405` | método errado para a rota (ex.: `POST /catalogo`) |
| `409` | compra recusada: produto inativo/inexistente, abaixo de R$ 5,00, venda já paga (vem com `"status": "pago"`) |
| `500` | erro no servidor (aparece nos logs da função no painel do Supabase) |
| `502` | o Asaas falhou; a venda fica cancelada e o carrinho tenta de novo com **outra** sessão |

Nos exemplos, troque `$TOKEN` pelo token do carrinho (no terminal: `TOKEN='...'`, não cole o token em chat/issue).
Para testar tudo de uma vez, de ponta a ponta: `python tools/testar_api_carrinho.py` (catálogo e status) e
`python tools/testar_pagamento.py` (cobrança; com `--pagar`, faz um PIX de verdade de R$ 5,00).

```bash
API=https://inyfohkrnmkoxtohldil.supabase.co/functions/v1/carrinho
```

---

## `GET /catalogo?versao=N` — baixar produtos e tags (RF04)

O carrinho manda a versão que tem (`0` se não tem nenhuma). Se for a atual, a resposta é `304` sem corpo; senão,
o catálogo inteiro. Vêm só os produtos **ativos** e as tags desses produtos. Preço em **centavos**; EPC em hexadecimal
maiúsculo. A versão sobe sozinha quando muda nome, preço ou `ativo` de um produto, ou qualquer tag (mudar só o estoque
não sobe).

```bash
curl -i "$API/catalogo?versao=0" -H "x-carrinho-token: $TOKEN"
```
```
HTTP/2 200
content-type: application/json; charset=utf-8

{"versao": 7,
 "produtos": [{"id": 1, "nome": "Leite Integral 1L", "preco": 549},
              {"id": 2, "nome": "Café Torrado 500g", "preco": 1890}, ...],
 "tags": [{"epc": "E2004717D9306426E17A0109", "produto": 7},
          {"epc": "E2004717D9706426E17E010C", "produto": 1}, ...]}
```
Os nomes vêm com acento, como estão no banco; o carrinho tira os acentos ao carregar (a fonte da tela só tem ASCII).

```bash
curl -i "$API/catalogo?versao=7" -H "x-carrinho-token: $TOKEN"
```
```
HTTP/2 304
```

## `POST /status` — batimento do carrinho (a cada 5 min)

Atualiza `ultimo_contato`, `bateria` e `fw` do carrinho e anota em `tags_desconhecidas` os EPCs lidos que não estão
cadastrados. Todos os campos são opcionais: `bateria` é `null` enquanto não houver medição; `fw` ausente mantém o
anterior. EPCs: minúsculas viram maiúsculas, repetidos contam uma vez, inválidos e já cadastrados são ignorados,
no máximo 50 por chamada.

```bash
curl -i -X POST "$API/status" -H "x-carrinho-token: $TOKEN" -H "Content-Type: application/json" \
     -d '{"bateria": 82, "fw": "1.3.0", "tags_desconhecidas": ["E2004717D9B06426E1820999"]}'
```
```
HTTP/2 200

{"ok": true}
```

## `POST /cobranca` — criar a cobrança PIX (RF06)

O carrinho manda uma **sessão** (UUID gerado por ele a cada tentativa de pagar) e os itens (id do produto e
quantidade; 1 a 48 produtos diferentes, 1 a 99 unidades, sem repetir produto). **O servidor calcula o valor** com os
preços do banco, cria a venda `aguardando`, cria a cobrança no Asaas e devolve o "copia e cola" do PIX, que o carrinho
desenha como QR. O QR vale **15 min** (`expira_em`).

```bash
curl -s -X POST "$API/cobranca" -H "x-carrinho-token: $TOKEN" -H "Content-Type: application/json" \
     -d '{"sessao": "9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f", "itens": [{"produto": 7, "qtd": 2}]}'
```
```
HTTP/2 200

{"venda_id": "e3c71581-e01d-4ac8-b3a9-9e13e88ca5dd", "valor": 500, "status": "aguardando",
 "pix_payload": "00020101021226820014br.gov.bcb.pix2560...6304ABCD", "expira_em": "2026-12-04T01:23:08.551+00:00"}
```
- **Mesma sessão = mesma venda:** repetir o pedido (ex.: a resposta se perdeu no Wi-Fi) devolve a mesma venda e o mesmo
  PIX, sem criar outra cobrança. Se a venda dessa sessão já terminou, vem com o `status` final (`pago`, `cancelado`...)
  e o carrinho deve gerar uma sessão nova para tentar de novo.
- **Mínimo de R$ 5,00:** o Asaas recusa PIX menor. Resposta `409 {"erro": "valor minimo do pix: R$ 5,00", "minimo": 500}`
  (nenhuma venda é criada).
- Produto inativo ou que não existe: `409 {"erro": "produto 7 indisponivel"}` (o carrinho baixa o catálogo de novo).
- O Asaas falhou: `502 {"erro": "falha no pix, tente de novo"}`; a venda fica `cancelado`.

## `GET /cobranca/{venda_id}` — já pagou? (RF09)

O carrinho pergunta a cada 3 s enquanto mostra o QR.

```bash
curl -s "$API/cobranca/e3c71581-e01d-4ac8-b3a9-9e13e88ca5dd" -H "x-carrinho-token: $TOKEN"
```
```
{"status": "aguardando"}          (depois: "pago", "cancelado" ou "expirado")
```
Quem marca `pago` normalmente é o webhook do Asaas (instantes depois do pagamento). Como rede de segurança, se a venda
ainda está `aguardando`, esta rota também consulta o Asaas (no máximo a cada 15 s). Passou de `expira_em`: vira
`expirado` e a cobrança é removida no Asaas (o QR deixa de valer).

## `DELETE /cobranca/{venda_id}` — cliente desistiu

```bash
curl -s -X DELETE "$API/cobranca/e3c71581-e01d-4ac8-b3a9-9e13e88ca5dd" -H "x-carrinho-token: $TOKEN"
```
```
{"status": "cancelado"}
```
Remove a cobrança no Asaas e marca a venda `cancelado`. Repetir não muda nada. Se já foi paga: `409
{"erro": "venda ja paga", "status": "pago"}` (o carrinho mostra "pagamento aprovado").

## Webhook do Asaas (`asaas-webhook`)

`https://inyfohkrnmkoxtohldil.supabase.co/functions/v1/asaas-webhook`, cadastrado no Asaas por
`python tools/configurar_asaas.py` (webhook "SmartCart"). O Asaas manda o cabeçalho `asaas-access-token`; sem ele, ou
com valor errado, `401`.

| Evento | O que acontece com a venda |
|---|---|
| `PAYMENT_RECEIVED`, `PAYMENT_CONFIRMED` | `pago` (mesmo se estava cancelada/expirada: dinheiro recebido é venda paga). O banco preenche `pago_em` e baixa o estoque **uma vez** |
| `PAYMENT_OVERDUE` | `expirado`, se ainda aguardando |
| `PAYMENT_DELETED` | `cancelado`, se ainda aguardando |
| outros, ou cobrança que não é de uma venda nossa | nada (responde `200 {"ok": true, "ignorado": true}`) |

A conta do Asaas é **compartilhada** com outro sistema (webhook "Mensalidades"): esse webhook também recebe os eventos
das nossas cobranças, e o nosso recebe os deles (e ignora).

## Exemplos de erro

```bash
curl -i "$API/catalogo?versao=0"                                   # 401 {"erro": "token ausente"}
curl -i "$API/catalogo?versao=0" -H "x-carrinho-token: errado"     # 401 {"erro": "token invalido"}
curl -i "$API/catalogo?versao=abc" -H "x-carrinho-token: $TOKEN"   # 400 {"erro": "versao invalida"}
curl -i -X POST "$API/catalogo" -H "x-carrinho-token: $TOKEN"      # 405 {"erro": "metodo nao permitido"}
curl -i "$API/nada" -H "x-carrinho-token: $TOKEN"                  # 404 {"erro": "rota inexistente"}
curl -i "$API/cobranca/123" -H "x-carrinho-token: $TOKEN"          # 400 {"erro": "id da venda invalido"}
```

---

## Para quem mexe na função

```bash
npx deno test supabase/functions/testes/                    # testes da lógica (sem rede); também rodam no GitHub Actions
npx deno check supabase/functions/carrinho/index.ts supabase/functions/asaas-webhook/index.ts   # tipos
npx supabase functions deploy carrinho asaas-webhook --use-api --remote=inyfohkrnmkoxtohldil --yes   # publica (sem Docker)
python tools/testar_api_carrinho.py                         # testa catálogo e status publicados
python tools/testar_pagamento.py                            # testa a cobrança (sem pagar)
```
- `index.ts` só faz HTTP e banco; validações e respostas ficam em `logica.ts` e `_shared/`, que são testados.
- `carrinho/asaas.ts` é o cliente do Asaas (cabeçalhos `access_token` e `User-Agent`, obrigatórios).
- A venda é criada pela função SQL `criar_venda` (migration `…000007_pagamento.sql`): itens e total numa transação só.
- Secrets das funções (`ASAAS_API_KEY`, `ASAAS_BASE_URL`, `ASAAS_CLIENTE_ID`, `ASAAS_WEBHOOK_TOKEN`): gravados por
  `python tools/configurar_asaas.py` a partir do `.env`. Para trocar a chave do Asaas: atualizar o `.env` e rodar de novo.
- A consulta do catálogo e o batimento são funções SQL (`catalogo_atual`, `carrinho_status`, migration
  `20261203000006_api_carrinho.sql`) que só a chave secreta pode chamar.
- Logs: painel do Supabase → *Edge Functions → carrinho* (ou *asaas-webhook*) *→ Logs*.
