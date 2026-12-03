-- SmartCart: métricas para o painel do admin. Só vendas PAGAS; dia no fuso de São Paulo.
-- security_invoker = true: a view respeita o RLS de quem consulta (sem isso, o anônimo leria as vendas).

create view public.vendas_por_dia with (security_invoker = true) as
select (v.pago_em at time zone 'America/Sao_Paulo')::date as dia,
       count(*)::integer                                  as vendas,
       sum(v.total)::bigint                               as faturamento,   -- centavos
       round(avg(v.total))::integer                       as ticket_medio   -- centavos
  from public.vendas v
 where v.status = 'pago'
 group by 1;

create view public.produtos_mais_vendidos with (security_invoker = true) as
select p.id                            as produto_id,
       p.nome,
       sum(i.qtd)::integer             as unidades,
       sum(i.qtd * i.preco_unit)::bigint as faturamento   -- centavos
  from public.venda_itens i
  join public.vendas v   on v.id = i.venda_id and v.status = 'pago'
  join public.produtos p on p.id = i.produto_id
 group by p.id, p.nome;
