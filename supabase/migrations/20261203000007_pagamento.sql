-- SmartCart: pagamento (fase 6, ajuste A7).
-- Erros que a Edge Function devolve ao carrinho usam SQLSTATE próprio: SC400 -> HTTP 400, SC409 -> HTTP 409.

alter table public.vendas
  add column expira_em     timestamptz,   -- quando o PIX deixa de valer (o carrinho mostra o QR até aqui)
  add column verificado_em timestamptz;   -- última consulta ao Asaas (rede de segurança se o webhook atrasar)
comment on column public.vendas.expira_em is 'Fim da validade do PIX desta venda; depois disso, aguardando vira expirado.';
comment on column public.vendas.verificado_em is 'Última vez que a função consultou o Asaas (no máximo a cada 15 s).';

-- Cria a venda e os itens numa transação só, com os preços do BANCO (o carrinho manda só produto e quantidade).
-- p_itens: [{"produto": 7, "qtd": 2}, ...] (a função já validou o formato; aqui confere o que depende do banco).
-- Mesma sessão -> devolve a venda que já existe ("nova": false), sem criar outra.
-- Retorno: {"nova": bool, "venda": {linha de vendas}}.
create function public.criar_venda(p_sessao uuid, p_carrinho text, p_itens jsonb)
returns jsonb
language plpgsql volatile set search_path = '' as $$
declare
  v           public.vendas;
  indisp      bigint;
  n_itens     integer;
  n_distintos integer;
  v_total     bigint;
begin
  select * into v from public.vendas where sessao = p_sessao;
  if found then
    if v.carrinho_id <> p_carrinho then
      raise exception 'sessao usada por outro carrinho' using errcode = 'SC409';
    end if;
    return jsonb_build_object('nova', false, 'venda', to_jsonb(v));
  end if;

  select count(*), count(distinct x.produto) into n_itens, n_distintos
    from jsonb_to_recordset(p_itens) as x(produto bigint, qtd integer);
  if n_itens = 0 or n_itens <> n_distintos then
    raise exception 'itens vazios ou repetidos' using errcode = 'SC400';
  end if;

  select x.produto into indisp
    from jsonb_to_recordset(p_itens) as x(produto bigint, qtd integer)
    left join public.produtos p on p.id = x.produto and p.ativo
   where p.id is null
   limit 1;
  if indisp is not null then
    raise exception 'produto % indisponivel', indisp using errcode = 'SC409';
  end if;

  select sum(p.preco::bigint * x.qtd) into v_total
    from jsonb_to_recordset(p_itens) as x(produto bigint, qtd integer)
    join public.produtos p on p.id = x.produto;
  if v_total <= 0 then
    raise exception 'compra sem valor' using errcode = 'SC409';
  end if;
  if v_total > 10000000 then   -- R$ 100.000,00
    raise exception 'valor alto demais' using errcode = 'SC409';
  end if;

  insert into public.vendas (sessao, carrinho_id, total)
  values (p_sessao, p_carrinho, v_total)
  on conflict (sessao) do nothing
  returning * into v;
  if not found then   -- o mesmo pedido chegou duas vezes ao mesmo tempo: devolve a venda do outro
    select * into v from public.vendas where sessao = p_sessao;
    return jsonb_build_object('nova', false, 'venda', to_jsonb(v));
  end if;

  insert into public.venda_itens (venda_id, produto_id, qtd, preco_unit)
  select v.id, x.produto, x.qtd, p.preco
    from jsonb_to_recordset(p_itens) as x(produto bigint, qtd integer)
    join public.produtos p on p.id = x.produto;

  return jsonb_build_object('nova', true, 'venda', to_jsonb(v));
end $$;

revoke execute on function public.criar_venda(uuid, text, jsonb) from public, anon, authenticated;
grant  execute on function public.criar_venda(uuid, text, jsonb) to service_role;
