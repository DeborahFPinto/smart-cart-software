-- SmartCart: associar uma tag lida pelo carrinho (tags_desconhecidas) a um produto, numa transação só (fase 10).
-- Chamada pelo admin (PWA) com POST /rest/v1/rpc/associar_tag. SECURITY INVOKER: vale o RLS de quem chama
-- (admin logado pode tudo; anônimo não tem permissão de executar).
-- Tag já cadastrada -> erro 23505 (o admin vê "Essa tag já está cadastrada"); nada fica pela metade.

create function public.associar_tag(p_epc text, p_produto bigint)
returns void
language plpgsql security invoker set search_path = '' as $$
declare
  v_epc text := upper(trim(p_epc));
begin
  insert into public.tags (epc, produto_id) values (v_epc, p_produto);
  delete from public.tags_desconhecidas where epc = v_epc;
end $$;

revoke execute on function public.associar_tag(text, bigint) from public, anon;
grant  execute on function public.associar_tag(text, bigint) to authenticated;
