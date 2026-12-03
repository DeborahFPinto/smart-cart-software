-- SmartCart: segurança.
-- Admin (usuário logado no Supabase Auth) pode tudo. Anônimo (chave pública) não vê nada.
-- O carrinho NÃO acessa as tabelas: ele fala só com a Edge Function, que usa a chave secreta (passa por cima do RLS).
-- O cadastro público de usuários fica DESLIGADO no painel (Authentication); as contas dos admins são criadas à mão.

alter table public.produtos           enable row level security;
alter table public.tags               enable row level security;
alter table public.carrinhos          enable row level security;
alter table public.tags_desconhecidas enable row level security;
alter table public.vendas             enable row level security;
alter table public.venda_itens        enable row level security;
alter table public.catalogo           enable row level security;

create policy "admin pode tudo" on public.produtos           for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.tags               for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.carrinhos          for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.tags_desconhecidas for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.vendas             for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.venda_itens        for all to authenticated using (true) with check (true);
create policy "admin pode tudo" on public.catalogo           for all to authenticated using (true) with check (true);

-- Segunda barreira: o anônimo não tem permissão nem de tentar.
revoke all on all tables in schema public from anon;

-- Funções de trigger não devem ser chamadas por fora.
revoke execute on function public.tocar_atualizado_em()   from public, anon, authenticated;
revoke execute on function public.subir_versao_catalogo() from public, anon, authenticated;
revoke execute on function public.ao_mudar_status_venda() from public, anon, authenticated;

-- ping(): consulta que só lê, chamada pelo robô do GitHub Actions para o projeto Free não pausar.
create function public.ping() returns timestamptz
language sql stable set search_path = '' as $$ select now() $$;
revoke execute on function public.ping() from public;
grant execute on function public.ping() to anon, authenticated;
