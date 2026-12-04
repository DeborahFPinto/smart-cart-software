// Edge Function "asaas-webhook": o Asaas avisa aqui quando uma cobrança muda (pago, vencido, removido).
// Cadastro do webhook: tools/configurar_asaas.py. Roda com verify_jwt = false: quem autentica é o cabeçalho
// asaas-access-token, comparado com o secret ASAAS_WEBHOOK_TOKEN.
// Regras:
//  - PAYMENT_RECEIVED / PAYMENT_CONFIRMED -> venda "pago" (mesmo se estava cancelada/expirada: dinheiro recebido);
//    o trigger do banco baixa o estoque uma vez só, então evento repetido não muda nada.
//  - PAYMENT_OVERDUE -> "expirado"; PAYMENT_DELETED -> "cancelado" (só se ainda aguardando).
//  - A conta do Asaas é compartilhada com outros sistemas: cobrança que não é de uma venda nossa é ignorada.
//  - Responde 200 rápido para todo evento válido (o Asaas reenvia e depois pausa a fila se não receber 200).
import { createClient } from "jsr:@supabase/supabase-js@2";
import { chaveSecretaSupabase, erro, ErroApi, iguaisSemPressa, json, lerJson } from "../_shared/http.ts";
import { lerEvento, origensPermitidas } from "../_shared/asaas.ts";

const db = createClient(Deno.env.get("SUPABASE_URL")!, chaveSecretaSupabase(), {
  auth: { persistSession: false, autoRefreshToken: false },
});
const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

Deno.serve(async (req) => {
  try {
    if (req.method !== "POST") return erro(405, "metodo nao permitido");
    const esperado = Deno.env.get("ASAAS_WEBHOOK_TOKEN") ?? "";
    if (esperado.length < 32 || !iguaisSemPressa(req.headers.get("asaas-access-token") ?? "", esperado)) {
      return erro(401, "token invalido");
    }

    const ev = lerEvento(await lerJson(req));
    if (!ev || !ev.situacao) return json(200, { ok: true, ignorado: true });

    // A venda é achada pelo id da cobrança; pela referência só enquanto a venda ainda não guardou esse id.
    let busca = await db.from("vendas").select("id").eq("asaas_payment_id", ev.pagamentoId).maybeSingle();
    if (!busca.data && ev.referencia && UUID.test(ev.referencia)) {
      busca = await db.from("vendas").select("id").eq("id", ev.referencia).is("asaas_payment_id", null).maybeSingle();
    }
    if (busca.error) throw busca.error;
    if (!busca.data) return json(200, { ok: true, ignorado: true }); // cobrança de outro sistema

    const { data, error } = await db.from("vendas")
      .update({ status: ev.situacao, asaas_payment_id: ev.pagamentoId })
      .eq("id", busca.data.id).in("status", origensPermitidas(ev.situacao)).select("id");
    if (error) throw error;
    console.log(`${ev.evento} ${ev.pagamentoId}: venda ${busca.data.id} ${data?.length ? "-> " + ev.situacao : "sem mudanca"}`);
    return json(200, { ok: true });
  } catch (e) {
    if (e instanceof ErroApi) return erro(e.status, e.message);
    console.error(e);
    return erro(500, "erro no servidor"); // o Asaas tenta de novo
  }
});
