# API do carrinho (Edge Function `carrinho`)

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
| `404` | rota inexistente |
| `405` | método errado para a rota (ex.: `POST /catalogo`) |
| `500` | erro no servidor (aparece nos logs da função no painel do Supabase) |

Nos exemplos, troque `$TOKEN` pelo token do carrinho (no terminal: `TOKEN='...'`, não cole o token em chat/issue).
Para testar tudo de uma vez, de ponta a ponta: `python tools/testar_api_carrinho.py`.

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

## Exemplos de erro

```bash
curl -i "$API/catalogo?versao=0"                                   # 401 {"erro": "token ausente"}
curl -i "$API/catalogo?versao=0" -H "x-carrinho-token: errado"     # 401 {"erro": "token invalido"}
curl -i "$API/catalogo?versao=abc" -H "x-carrinho-token: $TOKEN"   # 400 {"erro": "versao invalida"}
curl -i -X POST "$API/catalogo" -H "x-carrinho-token: $TOKEN"      # 405 {"erro": "metodo nao permitido"}
curl -i "$API/cobranca" -H "x-carrinho-token: $TOKEN"              # 404 {"erro": "rota inexistente"} (até a fase 6)
```

---

## Para quem mexe na função

```bash
npx deno test supabase/functions/testes/                    # testes da lógica (sem rede); também rodam no GitHub Actions
npx deno check supabase/functions/carrinho/index.ts         # checagem de tipos
npx supabase functions deploy carrinho --use-api --remote=inyfohkrnmkoxtohldil   # publica (sem Docker)
python tools/testar_api_carrinho.py                         # testa a função publicada
```
- `index.ts` só faz HTTP e banco; validações e respostas ficam em `logica.ts`, que é testada.
- A consulta do catálogo e o batimento são funções SQL (`catalogo_atual`, `carrinho_status`, migration
  `20261203000006_api_carrinho.sql`) que só a chave secreta pode chamar.
- Logs: painel do Supabase → *Edge Functions → carrinho → Logs*.
