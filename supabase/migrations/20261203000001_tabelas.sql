-- SmartCart: tabelas (contrato da seção 4.2 do docs/PLANO_SOFTWARE.md).
-- Valores em dinheiro sempre em CENTAVOS (integer). EPC sempre em hexadecimal maiúsculo, 24 caracteres (96 bits).

create table public.produtos (
  id            bigint generated always as identity primary key,
  sku           text not null unique,
  nome          text not null check (char_length(nome) between 1 and 30),  -- cabe numa linha da tela do carrinho
  preco         integer not null check (preco >= 0),                       -- centavos
  estoque       integer not null default 0,
  ativo         boolean not null default true,
  atualizado_em timestamptz not null default now()
);
comment on table public.produtos is 'Produtos à venda. Preço em centavos. Produto com venda não é apagado: desative (ativo = false).';

create table public.tags (
  epc        text primary key check (epc ~ '^[0-9A-F]{24}$'),
  produto_id bigint not null references public.produtos(id) on delete cascade,
  criado_em  timestamptz not null default now()
);
create index tags_produto_id_idx on public.tags (produto_id);
comment on table public.tags is 'Cada etiqueta RFID (EPC) aponta para um produto. Várias tags podem ser do mesmo produto.';

create table public.carrinhos (
  id             text primary key check (id ~ '^[a-z0-9-]{1,32}$'),   -- ex.: carrinho-01
  token_hash     text not null check (token_hash ~ '^[0-9a-f]{64}$'),  -- SHA-256 do token; o token em si nunca fica no banco
  ultimo_contato timestamptz,
  bateria        integer check (bateria between 0 and 100),
  fw             text
);
comment on table public.carrinhos is 'Carrinhos autorizados a usar a API. Cadastro com tools/novo_carrinho.py.';

create table public.tags_desconhecidas (
  epc         text primary key check (epc ~ '^[0-9A-F]{24}$'),
  carrinho_id text references public.carrinhos(id) on delete set null,
  visto_em    timestamptz not null default now()
);
comment on table public.tags_desconhecidas is 'Tags lidas por algum carrinho que ainda não estão em tags; o admin associa a um produto.';

create table public.vendas (
  id               uuid primary key default gen_random_uuid(),
  sessao           uuid not null unique,          -- gerada pelo carrinho: repetir o pedido devolve a mesma venda
  carrinho_id      text not null references public.carrinhos(id),
  status           text not null default 'aguardando'
                   check (status in ('aguardando', 'pago', 'cancelado', 'expirado')),
  total            integer not null check (total >= 0),   -- centavos, calculado no servidor
  asaas_payment_id text unique,
  pix_payload      text,
  criado_em        timestamptz not null default now(),
  pago_em          timestamptz
);
create index vendas_criado_em_idx on public.vendas (criado_em);
create index vendas_status_idx on public.vendas (status);

create table public.venda_itens (
  venda_id   uuid not null references public.vendas(id) on delete cascade,
  produto_id bigint not null references public.produtos(id),
  qtd        integer not null check (qtd > 0),
  preco_unit integer not null check (preco_unit >= 0),   -- preço no momento da venda (centavos)
  primary key (venda_id, produto_id)
);
create index venda_itens_produto_id_idx on public.venda_itens (produto_id);

-- Linha única com a versão do catálogo: sobe a cada mudança em produtos/tags (ver triggers).
create table public.catalogo (
  id     integer primary key default 1 check (id = 1),
  versao bigint not null default 1
);
insert into public.catalogo default values;
