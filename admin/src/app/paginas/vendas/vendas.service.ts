import { inject, Injectable } from '@angular/core';
import { SupabaseService } from '../../core/supabase.service';
import { StatusVenda, Venda, VendaItem } from '../../core/tipos';

export const LIMITE_VENDAS = 2000;

/** Vendas (criadas pela Edge Function do carrinho; o admin só consulta). */
@Injectable({ providedIn: 'root' })
export class VendasService {
  private readonly db = inject(SupabaseService).db;

  /** Vendas criadas no intervalo [de, ate) (instantes), mais recentes primeiro. */
  async listar(de: Date, ate: Date, status: StatusVenda | null): Promise<Venda[]> {
    let q = this.db
      .from('vendas')
      .select('id, carrinho_id, status, total, criado_em, pago_em, asaas_payment_id')
      .gte('criado_em', de.toISOString())
      .lt('criado_em', ate.toISOString())
      .order('criado_em', { ascending: false })
      .limit(LIMITE_VENDAS);
    if (status) q = q.eq('status', status);
    const { data, error } = await q;
    if (error) throw error;
    return data;
  }

  /** Itens da venda, com o preço da época (preco_unit). */
  async itens(vendaId: string): Promise<VendaItem[]> {
    const { data, error } = await this.db
      .from('venda_itens')
      .select('produto_id, qtd, preco_unit, produtos(nome, sku)')
      .eq('venda_id', vendaId);
    if (error) throw error;
    return data as unknown as VendaItem[];
  }
}
