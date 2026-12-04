---
name: SmartCart Admin
description: O cartaz de preço do carrinho inteligente, no celular e no computador.
colors:
  vinho: "#70020f"
  vinho-escuro: "#4f000a"
  on-vinho: "#ffffff"
  rosa: "#fedee1"
  rosa-claro: "#fff1f2"
  rosa-sobre-vinho: "#f4c6cb"
  vinho-suave: "#6d2a31"
  vinho-claro: "#c98a92"
  superficie: "#ffffff"
  fundo: "#fbf6f6"
  fio: "#ead9da"
  texto-2: "#5b4446"
  ok: "#1d6b3a"
  ok-fundo: "#dcf3e3"
  aviso: "#6e4a00"
  aviso-fundo: "#ffefc7"
  erro: "#a8131a"
  erro-fundo: "#ffe1de"
  neutro: "#5d5556"
  neutro-fundo: "#efe8e8"
typography:
  display:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "clamp(4.5rem, 11vw, 9rem)"
    fontWeight: 400
    lineHeight: 0.92
    letterSpacing: "0.005em"
  preco-g:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "clamp(3.5rem, 15vw, 5rem)"
    fontWeight: 400
    lineHeight: 1
    fontFeature: "tnum"
  headline:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "2.5rem"
    fontWeight: 400
    lineHeight: 1.1
    letterSpacing: "0.005em"
  headline-dialogo:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "1.75rem"
    fontWeight: 400
    lineHeight: 1.25
    letterSpacing: "0.005em"
  preco-m:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "2rem"
    fontWeight: 400
    lineHeight: 1
    fontFeature: "tnum"
  preco-p:
    fontFamily: "Anton, Arial Narrow, sans-serif"
    fontSize: "1.5rem"
    fontWeight: 400
    lineHeight: 1
    fontFeature: "tnum"
  title:
    fontFamily: "Roboto, system-ui, sans-serif"
    fontSize: "1.375rem"
    fontWeight: 600
    lineHeight: 1.27
  title-item:
    fontFamily: "Roboto, system-ui, sans-serif"
    fontSize: "1rem"
    fontWeight: 500
    lineHeight: 1.5
  body:
    fontFamily: "Roboto, system-ui, sans-serif"
    fontSize: "0.875rem"
    fontWeight: 400
    lineHeight: 1.43
  body-large:
    fontFamily: "Roboto, system-ui, sans-serif"
    fontSize: "1rem"
    fontWeight: 400
    lineHeight: 1.5
  label:
    fontFamily: "Roboto, system-ui, sans-serif"
    fontSize: "0.75rem"
    fontWeight: 600
    lineHeight: 1.33
  mono:
    fontFamily: "Roboto Mono, ui-monospace, monospace"
    fontSize: "0.8125rem"
    fontWeight: 400
    letterSpacing: "0.02em"
rounded:
  sm: "8px"
  md: "12px"
  lg: "16px"
  xl: "20px"
  pill: "999px"
spacing:
  xxs: "4px"
  xs: "8px"
  sm: "12px"
  md: "16px"
  lg: "20px"
  xl: "24px"
  xxl: "32px"
  xxxl: "48px"
components:
  faixa-topo:
    backgroundColor: "{colors.vinho}"
    textColor: "{colors.rosa}"
    height: "56px"
    padding: "0 8px 0 20px"
  botao-principal:
    backgroundColor: "{colors.vinho}"
    textColor: "{colors.on-vinho}"
    rounded: "{rounded.pill}"
    height: "40px"
  cartaz:
    backgroundColor: "{colors.rosa}"
    textColor: "{colors.vinho}"
    rounded: "{rounded.xl}"
    padding: "20px 24px"
  bloco:
    backgroundColor: "{colors.superficie}"
    textColor: "{colors.vinho}"
    rounded: "{rounded.xl}"
    padding: "20px 20px 16px"
  caixa:
    backgroundColor: "{colors.superficie}"
    rounded: "{rounded.lg}"
  caixa-cabecalho:
    backgroundColor: "{colors.rosa-claro}"
    textColor: "{colors.texto-2}"
    typography: "{typography.title-item}"
  item-lista:
    backgroundColor: "{colors.superficie}"
    height: "72px"
    padding: "12px 16px"
  item-lista-pressionado:
    backgroundColor: "{colors.rosa-claro}"
  selo:
    backgroundColor: "{colors.neutro-fundo}"
    textColor: "{colors.neutro}"
    typography: "{typography.label}"
    rounded: "{rounded.pill}"
    height: "24px"
    padding: "0 10px"
  selo-ok:
    backgroundColor: "{colors.ok-fundo}"
    textColor: "{colors.ok}"
  selo-aviso:
    backgroundColor: "{colors.aviso-fundo}"
    textColor: "{colors.aviso}"
  selo-erro:
    backgroundColor: "{colors.erro-fundo}"
    textColor: "{colors.erro}"
  nav-lateral-destino:
    textColor: "{colors.texto-2}"
    rounded: "24px"
    height: "48px"
    padding: "0 16px"
  nav-lateral-destino-hover:
    backgroundColor: "{colors.rosa-claro}"
    textColor: "{colors.vinho}"
  nav-lateral-destino-ativo:
    backgroundColor: "{colors.rosa}"
    textColor: "{colors.vinho}"
  nav-inferior:
    backgroundColor: "{colors.superficie}"
    textColor: "{colors.texto-2}"
    height: "64px"
  nav-inferior-pilula-ativa:
    backgroundColor: "{colors.rosa}"
    textColor: "{colors.vinho}"
    rounded: "15px"
    width: "56px"
    height: "30px"
  falha:
    backgroundColor: "{colors.erro-fundo}"
    textColor: "{colors.erro}"
    rounded: "{rounded.md}"
    padding: "12px 16px"
  esqueleto:
    backgroundColor: "{colors.neutro-fundo}"
    rounded: "7px"
    height: "14px"
---

# Design System: SmartCart Admin

## Overview

**Creative North Star: "O Cartaz de Gôndola"**

O admin do SmartCart fala a língua da sinalização de preço do supermercado: números de dinheiro enormes em Anton, "R$" pequeno, centavos elevados, vinho sobre rosa. A identidade vem do site do grupo (vinho, rosa-claro, Anton nos títulos, Roboto no texto) e foi aplicada por cima do Angular Material 3, que fornece a estrutura (campos, tabelas, diálogos, chips, botões) com os papéis de cor forçados para o vinho e o rosa exatos.

A densidade é de app de celular, não de painel corporativo: uma faixa vinho no topo, título de página em Anton vinho, conteúdo em caixas brancas com fio fino, e o que importa (o faturamento de hoje, o preço de cada produto, o valor de cada venda) em letra de cartaz, legível por quem está do outro lado da mesa. Tudo é plano: profundidade vem de fio de 1 px e de superfícies rosa, nunca de sombra.

A segunda metade do sistema é invisível: nada pula. Esqueletos no tamanho exato do conteúdo, alturas reservadas, fontes do próprio app com Anton em `font-display: block`, o layout certo já na primeira pintura e rolagem no documento. Essa estabilidade é regra de design, não detalhe técnico.

Rejeitado de forma explícita na direção: o painel genérico de cartões iguais com número médio e o verde padrão do Material como cor da marca.

**Key Characteristics:**
- Vinho `#70020f` e rosa `#fedee1` exatos do site do grupo, sem variação de matiz.
- Preço de cartaz (componente `app-preco`) como assinatura, reaproveitado no Painel, em Produtos, em Vendas e no detalhe da venda.
- Anton só para marca, títulos e números; Roboto para todo o resto; Roboto Mono para EPC, SKU e firmware.
- Plano, com fios finos `#ead9da` e cantos de 12 a 20 px.
- Celular primeiro: navegação inferior, listas de toque, diálogos em tela cheia; computador a partir de 840 px.
- Nada pula: esqueletos, alturas reservadas, fontes que esperam, primeira pintura no layout certo.

## Colors

Uma marca de duas cores (vinho e rosa) sobre um fundo branco levemente rosado, com cores de situação mantidas fora da família vinho para não serem confundidas com a marca.

### Primary
- **Vinho de Cartaz** (vinho): faixa do topo, títulos de página e de diálogo, todos os preços e números grandes, botão principal (preenchido), barra de hoje no gráfico, barra cheia do ranking, texto sobre rosa, contorno de foco, cursor de texto e `theme-color` do PWA. É `primary` do Material.
- **Vinho Fundo** (vinho-escuro): texto sobre seleção de texto; o tom mais escuro da marca, só para contraste.
- **Rosa de Etiqueta** (rosa): a superfície de destaque. Cartaz do faturamento de hoje, item de menu e aba ativos, cartões de "lidas e não cadastradas", caixa de total no detalhe da venda, trilho do ranking, texto da marca na faixa vinho, seleção de texto. É `primary-container` e `secondary-container` do Material.
- **Rosa Sussurro** (rosa-claro): cabeçalho das tabelas, hover de linha clicável e de destino do menu, linha pressionada na lista do celular, faixa de dia nas vendas do celular.
- **Rosa sobre Vinho** (rosa-sobre-vinho): texto secundário dentro da faixa vinho e do painel de marca do login (e-mail, frase de apresentação).
- **Vinho Suave** (vinho-suave): texto secundário sobre rosa (rodapé do cartaz, legenda das etiquetas pendentes), onde o cinza perderia contraste.
- **Vinho Desbotado** (vinho-claro): barras dos dias anteriores no gráfico de 14 dias (mesmo matiz, mais claro, contraste de pelo menos 3:1 com o branco) e a barra de rolagem.

### Neutral
- **Branco** (superficie): superfície de caixas, blocos, menu lateral, navegação inferior e diálogos.
- **Papel Rosado** (fundo): fundo do documento atrás de tudo.
- **Fio** (fio): toda borda e divisória de 1 px; também a grade do gráfico.
- **Texto Secundário** (texto-2): rótulos, legendas, subtítulo de página, destinos inativos do menu, cabeçalho de tabela. Puxado para o vinho para manter AA sobre branco e sobre rosa.

### Situação
- **Pago / Online / estoque bom** (ok sobre ok-fundo).
- **Aguardando / estoque baixo** (aviso sobre aviso-fundo).
- **Erro / sem estoque / bateria crítica** (erro sobre erro-fundo): também a caixa de falha e o erro dos diálogos.
- **Cancelado / Expirado / Offline / inativo** (neutro sobre neutro-fundo); `neutro-fundo` também é a cor base do esqueleto.

### Named Rules
**A Regra do Vinho Exato.** O vinho e o rosa são os do site do grupo, exatos; os papéis do Material são sobrescritos para eles. Nenhuma tela introduz outro matiz de marca.

**A Regra da Situação Fora da Marca.** Verde, âmbar e vermelho existem só nos selos e nas mensagens de situação, sempre em par texto escuro sobre fundo claro. O vinho nunca significa "erro" e o verde nunca é cor de marca.

**A Regra do Rosa que Aponta.** O rosa cheio marca o que está selecionado ou é o destaque da tela (aba ativa, cartaz do dia, etiqueta esperando cadastro, total da venda). Não é fundo de seção genérica.

## Typography

**Display Font:** Anton (com Arial Narrow, sans-serif)
**Body Font:** Roboto (com system-ui, sans-serif)
**Label/Mono Font:** Roboto Mono (com ui-monospace, monospace)

**Character:** Anton condensado e pesado faz a voz de cartaz de oferta; Roboto, neutro e legível, carrega controles e texto sem competir. As três fontes ficam em `admin/public/fonts` (licença OFL), servidas pelo próprio app.

### Hierarchy
- **Display** (Anton 400, clamp(4.5rem, 11vw, 9rem), 0.92): só o "Smart Cart" do painel de marca no login (4.5rem no celular).
- **Preço G** (Anton 400, clamp(3.5rem, 15vw, 5rem), 1): o faturamento de hoje no cartaz do Painel.
- **Headline** (Anton 400, 2.5rem; 2rem abaixo de 840 px; 1.1; vinho): título de cada página e do login, com `text-wrap: balance`.
- **Headline de diálogo** (Anton 400, 1.75rem, 1.25, vinho): título de todo diálogo, via variáveis `--mat-dialog-subhead-*`.
- **Preço M** (Anton 400, 2rem; 1.625rem no celular): números da faixa da semana; também a classe de número solto em Anton (contagem de vendas).
- **Preço P** (Anton 400, 1.5rem; 1.375rem em células de tabela): preço em listas e tabelas.
- **Anton menor**: marca na faixa do topo (1.625rem), ID do carrinho (1.5rem), posição no ranking (1.375rem).
- **Title** (Roboto 600, title-large do Material): título dos blocos do Painel. Title-medium (Roboto 500, 1rem) para o título da linha de lista e títulos dentro do cartaz.
- **Body** (Roboto 400, body-medium 0.875rem / body-large 1rem): texto corrido, células, rótulos de campo. Explicações limitadas a 68ch.
- **Label** (Roboto 600, label-medium 0.75rem): texto dos selos; label-large para cabeçalho de tabela e destinos do menu.
- **Mono** (Roboto Mono 400, 0.8125rem, 0.02em): EPC, SKU, firmware, comandos.

### Named Rules
**A Regra do Preço de Cartaz.** Todo valor em dinheiro de destaque passa pelo componente de preço: "R$" a 0.5em (no mínimo 0.75rem), reais inteiros em Anton com separador de milhar, centavos a 0.55em elevados, algarismos tabulares, e para leitor de tela o texto normal ("R$ 119,11"). Dinheiro em linha de texto (subtotais, legenda do ranking) usa Roboto com `tabular-nums`.

**A Regra da Voz Única do Anton.** Anton só em peso 400 e só para marca, títulos de página e de diálogo, preços e números grandes. Nunca em rótulos, botões, campos ou texto corrido.

**A Regra dos Algarismos Alinhados.** Todo número em coluna ou em comparação usa `font-variant-numeric: tabular-nums`, alinhado à direita nas tabelas.

## Layout

**Um breakpoint estrutural: 840 px.** Abaixo de 840 px é celular; a partir dele, computador. O valor vive em `LARGURA_COMPUTADOR` (`core/tela.ts`) e nas consultas `max-width: 839px` do CSS; os dois mudam juntos.

- **Computador:** faixa vinho fixa de 56 px no topo, menu lateral fixo de 224 px (borda direita de fio), conteúdo em coluna de até 1120 px centralizada com respiro de 24/32/48 px. Listas viram tabelas do Material com ordenação e paginador.
- **Celular:** a mesma faixa de 56 px (mais a área segura), navegação inferior fixa de 64 px com os cinco destinos, conteúdo com respiro de 16 px. Listas viram linhas de toque; a ação principal vira botão flutuante estendido 16 px acima da navegação, e a página ganha 96 px de folga embaixo para ele não cobrir o último item. Diálogos de edição ocupam a tela inteira.
- **Painel:** cartaz e faixa da semana lado a lado (1.25fr / 1fr) no computador; no celular empilham e a faixa vira três colunas separadas por fios verticais. Gráfico e ranking lado a lado (1.6fr / mínimo 280 px) a partir de 1000 px; acima disso o gráfico estica até a altura do ranking.
- **Carrinhos:** grade `auto-fill` com cartões de no mínimo 260 px.
- **Ritmo:** 4, 8, 12, 16, 20, 24, 32, 48 px. 16 px entre caixas e blocos, 12 px entre ferramentas, 20 px abaixo do subtítulo da página.
- **Áreas seguras:** faixa do topo, navegação inferior, botão flutuante e barra de ações do diálogo cheio somam `env(safe-area-inset-*)`.

**A Regra do Nada Pula.** A tela não muda de lugar quando os dados chegam:
1. **Esqueletos no tamanho exato:** enquanto carrega, cada número, linha e valor ocupa o espaço final com um esqueleto do mesmo tamanho (valor do cartaz 12rem x 4rem, valores da faixa 6rem x 1.75rem, linhas de lista com título e linha secundária, dez linhas no ranking, cartões de carrinho). Esqueletos no cartaz usam rosa (`#f6c7cc` a `#fbd6da`) em vez de cinza.
2. **Alturas reservadas:** subtítulo de página com `min-height: 1.25rem`, valor do cartaz com altura fixa (5.5rem; 4.75rem no celular), valores da faixa com 2.25rem, rótulos da faixa com `min-height: 2.5em` (cabem duas linhas), gráfico com altura fixa (260 px; 220 px no celular) e mensagem de vazio sobreposta a ele, linha de lista com no mínimo 72 px.
3. **Fontes que não trocam de largura:** Anton, Roboto e Roboto Mono servidas pelo app; Anton com `font-display: block` (títulos e preços esperam a fonte), Roboto e Mono com `swap`; Anton e Roboto pré-carregadas no `index.html`. Ícones com `display=block` para o nome do ícone nunca aparecer como texto.
4. **Primeira pintura no layout certo:** o serviço `Tela` lê `matchMedia('(max-width: 839px)')` na criação e expõe `celular` como signal; nenhum componente decide o layout depois de pintar.
5. **Rolagem no documento:** quem rola é a página, não uma caixa interna; o topo e o menu lateral são `sticky`, a navegação inferior é `fixed`. A barra do navegador do celular se recolhe normalmente.
6. **Atualizar mantém os números:** depois do primeiro carregamento, o botão de atualizar gira o ícone e mantém os valores na tela em vez de voltar ao esqueleto.
7. **Gráfico sem animação de entrada** (`animation: false`).

## Elevation & Depth

O sistema é plano. Não há sombras decorativas: profundidade vem de fio de 1 px (`fio`), da troca de superfície (fundo rosado, caixa branca, cartaz rosa) e da faixa vinho. Os componentes do Material que trazem elevação própria (diálogo, botão flutuante, menu, dica) ficam com a elevação padrão deles; nada recebe sombra a mais.

**A Regra do Anel de Estado.** O único "contorno forte" é estado, não enfeite: o cartão de carrinho online troca o fio por um anel interno de 2 px vinho (`inset 0 0 0 2px`); offline volta ao fio. O foco de teclado é um contorno de 2 px vinho afastado 2 px (dentro da linha, -2 px, em linhas de tabela).

## Shapes

Cantos arredondados médios e generosos, nunca vivos nem completamente redondos em superfícies: 12 px em caixas de falha, total e campos do tema (`corner-medium`), 16 px em caixas de lista e tabela e nas etiquetas pendentes (`corner-large`), 20 px em cartaz, faixa, blocos e cartões de carrinho, 8 px em erros de diálogo e esqueletos médios. Pílulas (999 px) em selos e botões do Material; o destino do menu lateral é uma pílula de 48 px de altura e a aba ativa do celular é uma pílula de 56 x 30 px. Diálogos em tela cheia perdem o canto (0). O detalhe da venda usa fio tracejado entre itens, como um cupom.

## Components

### Preço de cartaz (assinatura)
O elemento que identifica o sistema. "R$" pequeno no alto, reais em Anton, vírgula e centavos elevados, cor vinho por padrão (sobrescrita com `--sc-cor-preco`, por exemplo vendas não pagas em texto secundário). Três tamanhos: P (listas e tabelas), M (faixa da semana), G (cartaz do dia). Valores negativos usam o sinal de menos tipográfico.

### Faixa do topo e navegação
- **Faixa:** vinho, 56 px, "Smart Cart" em Anton rosa seguido de "admin" em Roboto 500 maiúsculo com espaçamento 0.08em (parte do logotipo, não um rótulo reutilizável); e-mail em rosa-sobre-vinho só no computador; botão de sair em rosa.
- **Menu lateral (computador):** destinos com ícone e rótulo, 48 px, pílula de 24 px de raio; texto secundário em repouso, rosa-claro no hover, rosa cheio com texto vinho e peso 600 quando ativo; transição de 150 ms ease-out.
- **Navegação inferior (celular):** cinco colunas iguais, ícone dentro de uma pílula de 56 x 30 px e rótulo label-medium; ativo com pílula rosa, texto vinho e rótulo 700.
- **Ícone ativo** passa a preenchido (`FILL 1`). Página nova = rota em `app.routes.ts` + item em `MENU` (`core/moldura.ts`) + ícone no `index.html`.

### Ícones
Material Symbols Outlined (opsz 24, peso 400, FILL 0..1, GRAD 0), carregados do Google Fonts com a lista `icon_names` e `display=block`. **Para usar um ícone novo:** acrescente o nome à lista `icon_names` do link no `admin/src/index.html`, mantendo a ordem alfabética (o Google exige); sem isso o ícone não existe na fonte baixada. Ícones decorativos ficam ao lado de texto; botões só de ícone sempre têm `aria-label` e dica.

### Buttons
- **Shape:** pílula do Material 3, 40 px de altura.
- **Principal:** `matButton="filled"`, vinho com texto branco, com ícone `add` à esquerda ("Novo produto", "Adicionar tag"); só no computador.
- **Ação flutuante (celular):** `matFab extended` fixo à direita, 16 px acima da navegação inferior; substitui o botão principal.
- **Texto:** `matButton` em vinho para ações secundárias ("Tentar de novo", "Ver vendas", "Mostrar mais").
- **Ícone:** `matIconButton` para atualizar, editar, excluir, sair; atualizar gira o ícone (0.9 s, linear) enquanto busca.

### Chips (filtros de status)
Chips de filtro do Material com fio como contorno; selecionado em vinho cheio com texto branco. No celular rolam de lado numa linha só, sem barra de rolagem visível.

### Selos de situação
Pílula de 24 px, label-medium 600, sem quebra de linha. Neutro por padrão; variantes ok, aviso e erro. Online/offline levam um ponto de 8 px na cor do texto. Usados para status da venda, nível de estoque, carrinho online e produto inativo (este com o nome riscado).

### Cards / Containers
- **Caixa:** branca, fio de 1 px, 16 px de canto, conteúdo cortado. No computador contém uma tabela com cabeçalho rosa-claro em label-large texto secundário, linhas clicáveis com hover rosa-claro e paginador separado por fio; no celular contém a lista de toque.
- **Cartaz:** rosa, texto vinho, 20 px de canto, 20/24 px de respiro (16/20 px no celular): título Roboto 600, preço G, rodapé em vinho-suave.
- **Faixa:** branca com fio, 20 px de canto; três pares rótulo/valor separados por fios (horizontais no computador, verticais no celular).
- **Bloco:** branco com fio, 20 px de canto, título Roboto 600 e legenda sutil.
- **Cartão de carrinho:** branco com fio, 20 px; ícone de carrinho e ID em Anton vinho, selo online/offline, lista de definição (último contato, bateria com ícone de nível, firmware em mono).
- **Etiqueta pendente:** superfície rosa, 16 px de canto, EPC em mono e ações à direita (largura total embaixo no celular).

### Lista de toque (celular)
Cada linha é um botão de largura total, 72 px no mínimo, 12/16 px de respiro: título title-medium com reticências, linha secundária com SKU em mono e selos, e o preço à direita. Pressionada fica rosa-claro. Linhas separadas por fio. Carrega 30 itens por vez com "Mostrar mais (n)". Vendas no celular são agrupadas por dia com uma faixa rosa-claro de rótulo vinho 700.

### Inputs / Fields
Campos contornados (`appearance="outline"`) do Material, cursor vinho. Busca com ícone de lupa à esquerda, crescendo de 280 px até 420 px (largura total no celular). Formulários em coluna com 16 px entre campos, no máximo 440 px; pares de campos lado a lado em linha com 12 px.

### Diálogos
Abertos sempre por `opcoesDialogo(celular, dados, largura)` (`core/dialogo.ts`): no computador, janela de 520 px (560 px para tags) até 95vw; no celular, tela cheia 100vw x 100dvh, sem canto, conteúdo esticando e barra de ações com fio em cima e área segura embaixo. Sem foco automático. Título em Anton vinho; erro em caixa erro-fundo de 8 px de canto.

### Painel: gráfico e ranking
Gráfico de barras de 14 dias: hoje em vinho, dias anteriores em vinho-claro, barras de canto 6 px e no máximo 32 px de largura, grade horizontal em fio, rótulos Roboto 11 px em texto secundário, dica escura (`#2b0a0d`) com texto Roboto. Ranking dos mais vendidos: posição em Anton vinho, nome e unidades, trilho rosa de 6 px com preenchimento vinho proporcional, faturamento em texto sutil.

### Estados vazios e de falha
Vazio: centralizado, 40 px de respiro, título title-medium e uma frase dizendo o que fazer. Falha: caixa erro-fundo de 12 px com a mensagem e "Tentar de novo".

## Do's and Don'ts

### Do:
- **Do** mostrar todo valor em dinheiro de destaque com o componente de preço de cartaz, em vinho.
- **Do** usar os tokens `--sc-*` e `--mat-sys-*` de `material-theme.scss` para cor e tipo; cor nova entra como token antes de ser usada.
- **Do** reservar o espaço de tudo que chega com os dados: esqueleto no tamanho final, `min-height` ou altura fixa.
- **Do** decidir celular ou computador pelo signal `Tela.celular()` e pelo breakpoint de 840 px, nunca por medição depois de pintar.
- **Do** abrir diálogos de edição com `opcoesDialogo` para ganhar tela cheia no celular.
- **Do** separar superfícies com fio de 1 px `#ead9da` e cantos de 12 a 20 px.
- **Do** acrescentar ícone novo à lista `icon_names` do `index.html`, em ordem alfabética.
- **Do** respeitar `prefers-reduced-motion`: o brilho do esqueleto para.

### Don't:
- **Don't** usar sombra decorativa em caixas, cartões ou blocos; a profundidade vem de fio e superfície.
- **Don't** usar Anton em peso diferente de 400, em rótulos, botões ou texto corrido.
- **Don't** usar o verde, o âmbar ou o vermelho de situação fora dos selos e mensagens de situação, nem o vinho como cor de erro.
- **Don't** fazer uma caixa interna rolar no lugar da página.
- **Don't** carregar fontes de texto de terceiros nem trocar o `font-display: block` do Anton.
- **Don't** montar o Painel como grade de cartões iguais com número médio; o número principal é cartaz, a semana é faixa.
- **Don't** colocar rótulo em maiúsculas espaçadas acima de títulos; o "admin" maiúsculo existe só no logotipo da faixa.
