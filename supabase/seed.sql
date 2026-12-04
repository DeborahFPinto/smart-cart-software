-- SmartCart: dados de teste. Produtos fictícios + as 11 tags reais que temos (produtos.json).
-- Alguns produtos têm 2 tags, para testar o agrupamento por quantidade no carrinho.
-- Pode rodar mais de uma vez: não duplica nada. Preço mínimo: 500 (R$ 5,00; regra do banco).
-- Aplicar no projeto remoto: npx supabase db push --include-seed

insert into public.produtos (sku, nome, preco, estoque) values
  ('LEITE-1L',     'Leite Integral 1L',      549, 40),
  ('CAFE-500',     'Café Torrado 500g',     1890, 25),
  ('ARROZ-5KG',    'Arroz Branco 5kg',      2790, 15),
  ('FEIJAO-1KG',   'Feijão Carioca 1kg',     849, 30),
  ('MACARRAO-500', 'Macarrão Espaguete 500g', 500, 35),
  ('CHOCO-90',     'Chocolate ao Leite 90g',  699, 50),
  ('AGUA-500',     'Água Mineral 500ml',      500, 60)
on conflict (sku) do nothing;

insert into public.tags (epc, produto_id)
select t.epc, p.id
  from (values
    ('E2004717D9B06426E1820113', 'LEITE-1L'),
    ('E2004717D9706426E17E010C', 'LEITE-1L'),
    ('E2004717DAF06426E196010B', 'CAFE-500'),
    ('E2004717DA306426E18A010B', 'CAFE-500'),
    ('E2004717DAB06426E192010C', 'ARROZ-5KG'),
    ('E2004717D9F06426E1860111', 'FEIJAO-1KG'),
    ('E2004717DBB06426E1A2010E', 'FEIJAO-1KG'),
    ('E2004717DB306426E19A0115', 'MACARRAO-500'),
    ('E2004717DA706426E18E010B', 'CHOCO-90'),
    ('E28069150000402D9DF4D166', 'CHOCO-90'),
    ('E2004717D9306426E17A0109', 'AGUA-500')
  ) as t(epc, sku)
  join public.produtos p on p.sku = t.sku
on conflict (epc) do nothing;
