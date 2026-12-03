-- SmartCart: regras automáticas do banco.

-- 1) produtos.atualizado_em acompanha qualquer alteração.
create function public.tocar_atualizado_em() returns trigger
language plpgsql set search_path = '' as $$
begin
  new.atualizado_em := now();
  return new;
end $$;

create trigger produtos_atualizado_em
  before update on public.produtos
  for each row execute function public.tocar_atualizado_em();

-- 2) Versão do catálogo: sobe quando muda algo que o carrinho baixa (nome, preço, ativo, tags).
--    Mudança só de estoque NÃO sobe a versão (senão cada venda faria os carrinhos baixarem tudo de novo).
create function public.subir_versao_catalogo() returns trigger
language plpgsql security definer set search_path = '' as $$
begin
  update public.catalogo set versao = versao + 1 where id = 1;
  return null;
end $$;

create trigger produtos_versao_ins_del
  after insert or delete on public.produtos
  for each statement execute function public.subir_versao_catalogo();

create trigger produtos_versao_upd
  after update on public.produtos
  for each row
  when (old.nome is distinct from new.nome
        or old.preco is distinct from new.preco
        or old.ativo is distinct from new.ativo)
  execute function public.subir_versao_catalogo();

create trigger tags_versao
  after insert or update or delete on public.tags
  for each statement execute function public.subir_versao_catalogo();

-- 3) Venda paga: preenche pago_em e baixa o estoque UMA vez (só na transição para 'pago').
--    Venda paga não volta para outro status.
create function public.ao_mudar_status_venda() returns trigger
language plpgsql security definer set search_path = '' as $$
begin
  if old.status = 'pago' and new.status <> 'pago' then
    raise exception 'venda % ja esta paga e nao pode mudar para %', old.id, new.status;
  end if;

  if new.status = 'pago' and old.status <> 'pago' then
    new.pago_em := coalesce(new.pago_em, now());
    update public.produtos p
       set estoque = p.estoque - i.qtd
      from public.venda_itens i
     where i.venda_id = new.id
       and p.id = i.produto_id;
  end if;

  return new;
end $$;

create trigger vendas_status
  before update of status on public.vendas
  for each row execute function public.ao_mudar_status_venda();
