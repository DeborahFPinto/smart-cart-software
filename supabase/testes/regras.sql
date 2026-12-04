-- Verifica as regras automáticas do banco. Roda dentro de uma transação e DESFAZ tudo no final (não suja o banco).
-- Uso:  npx supabase db query --remote --yes -f supabase/testes/regras.sql
-- Se alguma regra falhar, o comando termina com erro "FALHOU: ...". Se passar, não devolve nenhuma linha.
begin;

do $$
declare
  v0 bigint; v1 bigint; v2 bigint;
  est0 integer; est1 integer;
  p_id bigint; venda uuid := gen_random_uuid();
begin
  select id, estoque into p_id, est0 from public.produtos where sku = 'LEITE-1L';
  if p_id is null then raise exception 'FALHOU: rode o seed antes (produto LEITE-1L não existe)'; end if;

  -- 1) Mudar o preço sobe a versão do catálogo em 1.
  select versao into v0 from public.catalogo;
  update public.produtos set preco = preco + 1 where id = p_id;
  select versao into v1 from public.catalogo;
  if v1 <> v0 + 1 then raise exception 'FALHOU: preço mudou e a versão foi de % para %', v0, v1; end if;

  -- 2) Mudar só o estoque NÃO sobe a versão.
  update public.produtos set estoque = estoque + 10 where id = p_id;
  select versao into v2 from public.catalogo;
  if v2 <> v1 then raise exception 'FALHOU: só o estoque mudou e a versão subiu (% -> %)', v1, v2; end if;
  update public.produtos set estoque = estoque - 10 where id = p_id;

  -- 3) Venda paga baixa o estoque uma única vez.
  insert into public.carrinhos (id, token_hash) values ('carrinho-teste', repeat('0', 64));
  insert into public.vendas (id, sessao, carrinho_id, total) values (venda, gen_random_uuid(), 'carrinho-teste', 1098);
  insert into public.venda_itens (venda_id, produto_id, qtd, preco_unit) values (venda, p_id, 2, 549);
  update public.vendas set status = 'pago' where id = venda;
  select estoque into est1 from public.produtos where id = p_id;
  if est1 <> est0 - 2 then raise exception 'FALHOU: estoque deveria ser %, está %', est0 - 2, est1; end if;
  if (select pago_em from public.vendas where id = venda) is null then raise exception 'FALHOU: pago_em não foi preenchido'; end if;

  update public.vendas set status = 'pago' where id = venda;   -- webhook repetido
  select estoque into est1 from public.produtos where id = p_id;
  if est1 <> est0 - 2 then raise exception 'FALHOU: pagamento repetido baixou o estoque de novo (%)', est1; end if;

  -- 4) Venda paga não volta para outro status.
  begin
    update public.vendas set status = 'cancelado' where id = venda;
    raise exception 'FALHOU: venda paga virou cancelada';
  exception when raise_exception then
    if sqlerrm like 'FALHOU%' then raise; end if;
  end;

  -- 5) As views contam a venda paga.
  if not exists (select 1 from public.produtos_mais_vendidos where produto_id = p_id and unidades >= 2) then
    raise exception 'FALHOU: produtos_mais_vendidos não contou a venda';
  end if;
  if not exists (select 1 from public.vendas_por_dia where vendas >= 1) then
    raise exception 'FALHOU: vendas_por_dia não contou a venda';
  end if;

  -- 6) O banco recusa EPC inválido e nome comprido.
  begin
    insert into public.tags (epc, produto_id) values ('e2004717d9b06426e1820113', p_id);
    raise exception 'FALHOU: aceitou EPC em minúsculas';
  exception when check_violation then null;
  end;
  begin
    insert into public.produtos (sku, nome, preco) values ('X', repeat('a', 31), 500);
    raise exception 'FALHOU: aceitou nome com 31 caracteres';
  exception when check_violation then null;
  end;
  -- preço mínimo R$ 5,00 (o Asaas recusa PIX abaixo disso)
  begin
    insert into public.produtos (sku, nome, preco) values ('X', 'Barato', 499);
    raise exception 'FALHOU: aceitou produto abaixo de R$ 5,00';
  exception when check_violation then null;
  end;
  begin
    update public.produtos set preco = 499 where id = p_id;
    raise exception 'FALHOU: aceitou baixar o preço para menos de R$ 5,00';
  exception when check_violation then null;
  end;

  -- 7) catalogo_atual: null na versão atual; senão só produtos ativos e as tags deles.
  select versao into v0 from public.catalogo;
  if public.catalogo_atual(v0) is not null then raise exception 'FALHOU: catalogo_atual não devolveu null na versão atual'; end if;
  update public.produtos set ativo = false where id = p_id;
  if (select public.catalogo_atual(0) -> 'produtos') @> jsonb_build_array(jsonb_build_object('id', p_id)) then
    raise exception 'FALHOU: catalogo_atual trouxe produto inativo';
  end if;
  if (select public.catalogo_atual(0) -> 'tags') @> jsonb_build_array(jsonb_build_object('produto', p_id)) then
    raise exception 'FALHOU: catalogo_atual trouxe tag de produto inativo';
  end if;
  update public.produtos set ativo = true where id = p_id;
  if not (select public.catalogo_atual(0) -> 'tags') @> jsonb_build_array(jsonb_build_object('produto', p_id)) then
    raise exception 'FALHOU: catalogo_atual não trouxe as tags do produto';
  end if;

  -- 8) carrinho_status: anota só EPC válido e sem cadastro; atualiza o contato.
  if public.carrinho_status('carrinho-teste', 82, '1.3.0',
       array['AAAAAAAAAAAAAAAAAAAAAAAA', 'AAAAAAAAAAAAAAAAAAAAAAAA', 'invalido',
             (select epc from public.tags where produto_id = p_id limit 1)]) <> 1 then
    raise exception 'FALHOU: carrinho_status deveria anotar 1 EPC';
  end if;
  if not exists (select 1 from public.tags_desconhecidas where epc = 'AAAAAAAAAAAAAAAAAAAAAAAA' and carrinho_id = 'carrinho-teste') then
    raise exception 'FALHOU: EPC desconhecido não foi anotado';
  end if;
  if not exists (select 1 from public.carrinhos where id = 'carrinho-teste' and ultimo_contato is not null
                   and bateria = 82 and fw = '1.3.0') then
    raise exception 'FALHOU: carrinho_status não atualizou o carrinho';
  end if;

  -- 9) criar_venda: total com o preço do banco; mesma sessão devolve a mesma venda; inativo/repetido recusado.
  declare
    s uuid := gen_random_uuid();
    r1 jsonb; r2 jsonb; preco integer;
  begin
    select p.preco into preco from public.produtos p where p.id = p_id;
    r1 := public.criar_venda(s, 'carrinho-teste', jsonb_build_array(jsonb_build_object('produto', p_id, 'qtd', 3)));
    if not (r1 ->> 'nova')::boolean or (r1 -> 'venda' ->> 'total')::int <> 3 * preco then
      raise exception 'FALHOU: criar_venda deveria criar a venda com total %: %', 3 * preco, r1;
    end if;
    if (select count(*) from public.venda_itens where venda_id = (r1 -> 'venda' ->> 'id')::uuid and qtd = 3 and preco_unit = preco) <> 1 then
      raise exception 'FALHOU: criar_venda não gravou o item com o preço do banco';
    end if;
    r2 := public.criar_venda(s, 'carrinho-teste', jsonb_build_array(jsonb_build_object('produto', p_id, 'qtd', 1)));
    if (r2 ->> 'nova')::boolean or r2 -> 'venda' ->> 'id' <> r1 -> 'venda' ->> 'id' then
      raise exception 'FALHOU: mesma sessão criou outra venda';
    end if;

    update public.produtos set ativo = false where id = p_id;
    begin
      perform public.criar_venda(gen_random_uuid(), 'carrinho-teste', jsonb_build_array(jsonb_build_object('produto', p_id, 'qtd', 1)));
      raise exception 'FALHOU: criar_venda aceitou produto inativo';
    exception when sqlstate 'SC409' then null;
    end;
    update public.produtos set ativo = true where id = p_id;

    begin
      perform public.criar_venda(gen_random_uuid(), 'carrinho-teste',
        jsonb_build_array(jsonb_build_object('produto', p_id, 'qtd', 1), jsonb_build_object('produto', p_id, 'qtd', 2)));
      raise exception 'FALHOU: criar_venda aceitou produto repetido';
    exception when sqlstate 'SC400' then null;
    end;
  end;

  -- 10) associar_tag: grava a tag, tira de tags_desconhecidas e sobe a versão do catálogo; repetida dá erro.
  select versao into v0 from public.catalogo;
  perform public.associar_tag('aaaaaaaaaaaaaaaaaaaaaaaa', p_id);
  if not exists (select 1 from public.tags where epc = 'AAAAAAAAAAAAAAAAAAAAAAAA' and produto_id = p_id) then
    raise exception 'FALHOU: associar_tag não gravou a tag';
  end if;
  if exists (select 1 from public.tags_desconhecidas where epc = 'AAAAAAAAAAAAAAAAAAAAAAAA') then
    raise exception 'FALHOU: associar_tag não tirou a tag de tags_desconhecidas';
  end if;
  if (select versao from public.catalogo) <= v0 then raise exception 'FALHOU: associar_tag não subiu a versão'; end if;
  begin
    perform public.associar_tag('AAAAAAAAAAAAAAAAAAAAAAAA', p_id);
    raise exception 'FALHOU: associar_tag aceitou tag repetida';
  exception when unique_violation then null;
  end;
end $$;

rollback;
