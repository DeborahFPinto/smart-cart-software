-- SmartCart: funções usadas pela Edge Function carrinho (fase 3, rotas /catalogo e /status).
-- Só a chave secreta (papel service_role, que a função usa) pode chamar; admin e anônimo não.

-- O carrinho se identifica pelo hash do token: busca direta e sem dois carrinhos com o mesmo token.
create unique index carrinhos_token_hash_idx on public.carrinhos (token_hash);

-- Catálogo inteiro numa consulta só (versão e dados da mesma "foto" do banco).
-- Devolve null se p_versao já é a versão atual (a função responde 304).
-- Só produtos ativos, e só as tags desses produtos.
create function public.catalogo_atual(p_versao bigint)
returns jsonb
language sql stable set search_path = '' as $$
  select case when c.versao = p_versao then null else jsonb_build_object(
    'versao', c.versao,
    'produtos', coalesce((select jsonb_agg(jsonb_build_object('id', p.id, 'nome', p.nome, 'preco', p.preco) order by p.id)
                            from public.produtos p where p.ativo), '[]'::jsonb),
    'tags', coalesce((select jsonb_agg(jsonb_build_object('epc', t.epc, 'produto', t.produto_id) order by t.epc)
                        from public.tags t join public.produtos p on p.id = t.produto_id where p.ativo), '[]'::jsonb))
  end
  from public.catalogo c where c.id = 1
$$;

-- Batimento do carrinho: atualiza o contato/bateria/firmware e anota os EPCs lidos que não têm produto.
-- EPC inválido ou já cadastrado é ignorado. Devolve quantos EPCs foram anotados (novos ou vistos de novo).
create function public.carrinho_status(p_carrinho text, p_bateria integer, p_fw text, p_epcs text[])
returns integer
language plpgsql volatile set search_path = '' as $$
declare
  n integer;
begin
  update public.carrinhos
     set ultimo_contato = now(), bateria = p_bateria, fw = coalesce(p_fw, fw)
   where id = p_carrinho;

  insert into public.tags_desconhecidas (epc, carrinho_id, visto_em)
  select distinct e, p_carrinho, now()
    from unnest(coalesce(p_epcs, '{}'::text[])) as e
   where e ~ '^[0-9A-F]{24}$'
     and not exists (select 1 from public.tags t where t.epc = e)
  on conflict (epc) do update set carrinho_id = excluded.carrinho_id, visto_em = excluded.visto_em;
  get diagnostics n = row_count;
  return n;
end $$;

revoke execute on function public.catalogo_atual(bigint)                      from public, anon, authenticated;
revoke execute on function public.carrinho_status(text, integer, text, text[]) from public, anon, authenticated;
grant  execute on function public.catalogo_atual(bigint)                      to service_role;
grant  execute on function public.carrinho_status(text, integer, text, text[]) to service_role;
