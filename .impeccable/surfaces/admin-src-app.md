---
version: 1
slug: "admin-src-app"
primary_target: "admin/src/app"
related_targets: []
---

# Superfície: SmartCart Admin (PWA, todas as telas logadas + login)

Modo: Operate. Público: equipe e banca na demo, no celular, mostrando a tela para outra pessoa sob luz de sala/laboratório.
Tarefa principal: abrir o Painel e ver quanto o carrinho vendeu hoje; secundárias: preço/estoque, etiquetas lidas, vendas, carrinhos.
Restrições: identidade do site do grupo (vinho #70020f, rosa #fedee1, Anton + Roboto); Angular Material 3; sem layout shift.
Caminho: code-led (sem geração de imagem nesta máquina). Direção fixada pelo usuário (seguir o site): sem sorteio de direção.

## Direction contract
THESIS: o admin é o "cartaz de preço" do carrinho: números de dinheiro grandes em Anton, como as etiquetas de gôndola e os
cartazes de oferta do mercado (R$ pequeno, reais enormes, centavos elevados). Recusa o painel genérico de cartões
iguais com número médio e o verde padrão do Material.
OWN-WORLD: faixa vinho #70020f no topo (como o cabeçalho do site) com "Smart Cart" em Anton rosa #fedee1; fundo branco
levemente rosado; rosa #fedee1 como superfície de destaque (aba/menu selecionado, cartaz do dia); títulos de página em
Anton vinho; texto e controles em Roboto; EPC em mono; status em pílulas (pago verde, aguardando âmbar, cancelado/expirado
cinza); bordas finas e cantos de 12 a 16 px; sem sombras decorativas.
STORY: quem abre vê na hora o faturamento de hoje em letra de cartaz, entende a semana numa faixa de três números, vê
os 14 dias no gráfico vinho e o que mais saiu; nas listas, toca na linha para editar.
FIRST VIEWPORT (celular, Painel): faixa vinho 56 px com a marca e o botão sair; título "Painel" em Anton; cartaz rosa de
largura total com "Faturamento de hoje" e o valor em Anton ~64 px vinho com centavos elevados, e "3 vendas pagas"; faixa
de 3 números (7 dias, vendas, ticket) separados por fios; começo do gráfico. Barra de navegação inferior fixa com 5
destinos (ícone + rótulo, selecionado em pílula rosa).
FORM: sinalização de preço de supermercado aplicada a app Material; posição 1 da lista; seed: pinned-by-user.
SIGNATURE: o "preço de cartaz" (componente app-preco) reaproveitado no Painel, em Produtos e no detalhe da venda.
FINISH: unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance
