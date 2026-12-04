# Product

<!-- impeccable:product-schema 1 -->

## Platform

web

## Users
Equipe do SmartCart (4 alunos de Engenharia Eletrônica da UTFPR) e a banca/professor da disciplina Oficina de
Integração 2026. Usam o **admin** principalmente no celular, durante testes e na apresentação do projeto: mostram a
tela para outra pessoa enquanto o carrinho real funciona ao lado. Pensado para parecer produto de um mercadinho real,
mas o uso confirmado é a demonstração.

## Product Purpose
SmartCart é um carrinho de supermercado com leitor RFID UHF (ESP32 + YRM100 + tela de toque): o cliente põe o produto
no cesto, o carrinho soma sozinho e cobra por PIX na própria tela. O **admin** (PWA, RF05) é onde a loja cadastra
produtos e etiquetas RFID, acompanha vendas e pagamentos e vê se os carrinhos estão online. Sucesso: na demo, a banca
entende em segundos que o carrinho vendeu, quanto entrou e o que mais saiu.

## Positioning
O admin mostra o carrinho físico trabalhando: etiquetas lidas pelo carrinho que ainda não têm produto, vendas pagas por
PIX no próprio carrinho, bateria e último contato de cada carrinho. Nenhum painel de loja genérico tem esse vínculo com
o hardware.

## Operating Context
- Tela principal no celular: **Painel** (faturamento de hoje, últimos 7 dias, gráfico de 14 dias, mais vendidos).
- Fluxo sem cabo: etiqueta nova lida pelo carrinho aparece em "Lidas e não cadastradas"; o admin escolhe o produto.
- Dados vêm do Supabase (Postgres com RLS); só vendas **pagas** entram nas métricas; datas no fuso de São Paulo.
- Hospedado na VPS do Felipe (Nginx + HTTPS), instalável como app (PWA).

## Capabilities and Constraints
- Angular 22 (standalone, signals, OnPush, sem zone.js) + Angular Material 3 + supabase-js; só a chave pública.
- Dinheiro em centavos; preços em reais com vírgula; textos em português do Brasil.
- Telas: login, Painel, Produtos, Tags (cadastradas e lidas não cadastradas), Vendas (filtro e detalhe), Carrinhos.
- Sem cadastro público: contas de admin criadas à mão no Supabase.

## Brand Commitments
Seguir a identidade do site do grupo (https://deborahfpinto.github.io/smart-cart/), confirmada pelo Felipe em 03/12/2026:
vinho `#70020f`, rosa-claro `#fedee1`, fonte **Anton** nos títulos, Roboto no texto. Nome: "Smart Cart" / SmartCart.

## Evidence on Hand
Catálogo real de 7 produtos (água, arroz, café, chocolate, feijão, leite, macarrão), 11 tags e o `carrinho-01` no banco.
Ainda não há vendas reais (chegam com a fase 7); qualquer venda em print ou teste é dado de demonstração.

## Product Principles
- O carrinho físico é o protagonista: mostrar o que ele fez (vendeu, leu, está ligado), não números soltos.
- Legível de longe: a tela é mostrada para outra pessoa, então os números importantes são grandes e claros.
- Nada pula: a tela não muda de lugar quando os dados chegam.
- Português simples e direto, sem jargão de banco de dados.

## Accessibility & Inclusion
Contraste WCAG AA, alvos de toque de pelo menos 44 px, funciona com teclado e leitor de tela (rótulos em português).
