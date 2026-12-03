-- O Supabase criou a função public.rls_auto_enable() (gatilho que liga o RLS sozinho em toda tabela nova do schema public).
-- Ela é SECURITY DEFINER e ficava exposta em /rest/v1/rpc; não precisa ser chamada por ninguém (o gatilho roda sozinho).
revoke execute on function public.rls_auto_enable() from public, anon, authenticated;
