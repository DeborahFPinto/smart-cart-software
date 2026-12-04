-- Preço mínimo de produto: R$ 5,00 (500 centavos). Decisão do Gabriel em 03/12/2026.
-- O Asaas recusa PIX abaixo de R$ 5,00; com todo produto custando pelo menos isso, qualquer compra (até de 1 item)
-- consegue ser paga. A função carrinho continua recusando compra abaixo de R$ 5,00 (409), como segunda barreira.

-- Produtos que estavam abaixo do mínimo (Água 2,50 e Macarrão 4,79 do seed) passam a custar R$ 5,00.
-- O gatilho de produtos sobe a versão do catálogo, então os carrinhos baixam os preços novos.
update public.produtos set preco = 500 where preco < 500;

-- Troca a regra "preco >= 0" da criação da tabela por "preco >= 500".
alter table public.produtos drop constraint if exists produtos_preco_check;
alter table public.produtos add constraint produtos_preco_check check (preco >= 500);
