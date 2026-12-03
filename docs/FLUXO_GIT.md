# SmartCart — Fluxo de branches e commits

Regras simples para 4 pessoas trabalharem no mesmo repositório sem quebrar a `main`. As fases estão em
[`PLANO_IMPLEMENTACAO.md`](PLANO_IMPLEMENTACAO.md).

## 1. Regras
1. **A `main` sempre funciona:** compila, passa nos testes e pode ser gravada na placa a qualquer momento.
2. **Ninguém faz commit direto na `main`.** Todo trabalho acontece numa branch.
3. **Uma branch por fase**, com o nome da tabela abaixo. Quando a fase termina (todos os itens de "Pronto quando"
   marcados), ela é mesclada na `main` e apagada.
4. **Antes de mesclar:** testes passando no PC e selo verde no GitHub Actions.
5. **Segredos nunca entram no git** (`segredos.h`, `.env`, chaves). Se algum vazar, **troquem a chave na hora**; apagar o
   commit não resolve, porque o repositório é público e o histórico já foi copiado.

## 2. Branches das fases

| Fase | Branch | Exemplo de commit |
|---|---|---|
| 0 | `fase-00-estrutura` | `Move o firmware para firmware/smartcart` |
| 1 | `fase-01-banco` | `Cria tabelas de produtos, tags e vendas` |
| 2 | `fase-02-firmware-modular` | `Separa a comunicação com o RFID em rfid.h` |
| 3 | `fase-03-api-catalogo` | `Adiciona a rota GET /catalogo` |
| 4 | `fase-04-catalogo-local` | `Carrega o catálogo da LittleFS na inicialização` |
| 5 | `fase-05-rede` | `Cria a tarefa de rede no núcleo 0` |
| 6 | `fase-06-pagamento-backend` | `Cria a cobrança PIX no Asaas` |
| 7 | `fase-07-pagamento-carrinho` | `Mostra o QR do PIX na tela de pagamento` |
| 8 | `fase-08-firmware-final` | `Adiciona o botão de cancelar compra` |
| 9 | `fase-09-pwa-base` | `Adiciona login no admin` |
| 10 | `fase-10-pwa-cadastros` | `Adiciona a tela de tags não cadastradas` |
| 11 | `fase-11-pwa-painel` | `Adiciona o gráfico de vendas por dia` |
| 12 | `fase-12-validacao` | `Registra a medição do tempo de resposta` |

**Fora das fases:**
- `correcao-<assunto>` para consertar algo que já está na `main` (ex.: `correcao-preco-arredondado`).
- `docs-<assunto>` só para documentação (ex.: `docs-roteiro-demo`).
- Duas pessoas na mesma fase? Cada uma cria uma sub-branch a partir da branch da fase
  (ex.: `fase-10-pwa-cadastros-vendas`) e mescla nela; só a branch da fase vai para a `main`.

## 3. Passo a passo

### Começar uma fase
```bash
git switch main
git pull
git switch -c fase-03-api-catalogo
```

### Durante a fase
```bash
git status                       # confira o que mudou (nenhum segredo na lista!)
git add <arquivos>               # adicione pelo nome; evite "git add ." sem olhar o status antes
git commit -m "Adiciona a rota GET /catalogo"
git push -u origin fase-03-api-catalogo   # a 1ª vez; depois, só "git push"
```
Façam push pelo menos **uma vez por dia de trabalho**: serve de backup e roda os testes no GitHub.

### Trazer o que entrou na `main` enquanto vocês trabalhavam
```bash
git switch main && git pull
git switch fase-03-api-catalogo
git merge main                   # resolva os conflitos, se houver, e rode os testes de novo
git push
```

### Terminar a fase (mesclar direto na `main`)
```bash
# 1. a branch atualizada com a main e os testes passando (seção anterior)
git switch main
git pull
git merge --no-ff fase-03-api-catalogo -m "Conclui a fase 3: API do catálogo"
bash test/sim/run_all.sh         # confirme na main antes de subir
git push
# 2. apague a branch (no PC e no GitHub)
git branch -d fase-03-api-catalogo
git push origin --delete fase-03-api-catalogo
```
O `--no-ff` cria um commit de merge mesmo quando não seria necessário. Assim, o histórico mostra claramente onde cada
fase começou e terminou.

**Alternativa pelo GitHub:** abrir um *Pull Request* da branch para a `main` e clicar em "Create a merge commit". Tem o
mesmo efeito e deixa a revisão registrada; é o melhor caminho quando outra pessoa precisa olhar antes (por exemplo,
mudança no contrato da API).

### Marcar os marcos (opcional)
```bash
git tag -a m1-catalogo -m "Marco M1: catálogo integrado"
git push origin m1-catalogo
```
Sugestão: `m1-catalogo` (fase 5), `m2-pagamento` (fase 7), `m3-admin` (fase 11), `v1.0` (fase 12).

## 4. Mensagens de commit

**Formato:** uma linha, em português, começando com o verbo no presente (`Adiciona`, `Corrige`, `Remove`, `Atualiza`,
`Move`, `Separa`, `Ajusta`), dizendo **o que** muda. Até ~70 caracteres, sem ponto final. Acentos podem ser usados.

| Bom | Ruim |
|---|---|
| `Adiciona a rota POST /status` | `ajustes` |
| `Corrige o total quando a quantidade passa de 9` | `fix` |
| `Remove o QR de demonstração do modo normal` | `mudanças no firmware` |
| `Atualiza o contrato da API com o verify_jwt desligado` | `wip` / `teste` / `agora vai` |

- **Um assunto por commit.** "Adiciona a rota" e "corrige o README" são dois commits.
- Se o "porquê" não for óbvio, deixem uma linha em branco e expliquem no corpo:
  ```bash
  git commit -m "Desliga o verify_jwt das funções" -m "O webhook do Asaas não manda JWT do Supabase."
  ```
- Commit que deixa os testes quebrados não deveria existir; se acontecer, o próximo commit conserta antes do push.

## 5. Antes de mesclar uma fase (checklist)
- [ ] Todos os itens de "Pronto quando" da fase marcados no `PLANO_IMPLEMENTACAO.md`.
- [ ] `bash test/sim/run_all.sh` passando no PC (e os testes das funções e o build do admin, a partir das fases 3 e 9).
- [ ] Selo verde do GitHub Actions no último commit da branch.
- [ ] `git status` limpo e nenhum segredo em `git diff main --stat`.
- [ ] `README.md`, `CLAUDE.md` e `PLANO_SOFTWARE.md` atualizados, se a fase mudou algo que eles descrevem.
- [ ] Se o contrato da API ou o banco mudou: o grupo foi avisado.

## 6. Problemas comuns
| Situação | O que fazer |
|---|---|
| Commitei na `main` sem querer (ainda sem push) | `git switch -c fase-XX-nome` (leva os commits) → `git switch main` → `git reset --hard origin/main` |
| Conflito no `git merge main` | Abra os arquivos marcados com `<<<<<<<`, escolha o certo, `git add` e `git commit`; rode os testes |
| Esqueci um arquivo no último commit (ainda sem push) | `git add <arquivo>` e `git commit --amend --no-edit` |
| Commitei um segredo | Troque a chave/senha **primeiro**; depois avise o grupo. Não adianta só apagar o arquivo |
| `run_all.sh` falha com `$'\r': command not found` | Quebra de linha do Windows; o `.gitattributes` da fase 0 resolve. Antes disso: `git checkout -- test/sim/run_all.sh` |
| A Arduino IDE não acha o sketch | A pasta e o `.ino` precisam ter o mesmo nome (`firmware/smartcart/smartcart.ino`) |
