import { inject, Injectable } from '@angular/core';
import { somarDias } from '../../core/formato';
import { SupabaseService } from '../../core/supabase.service';
import { ProdutoVendido, VendasDoDia } from './painel.logica';

@Injectable({ providedIn: 'root' })
export class PainelService {
  private readonly db = inject(SupabaseService).db;

  /** Linhas de vendas_por_dia dos últimos `dias` dias até `hoje` ("AAAA-MM-DD", fuso de São Paulo). */
  async vendasPorDia(hoje: string, dias = 14): Promise<VendasDoDia[]> {
    const { data, error } = await this.db
      .from('vendas_por_dia')
      .select('dia, vendas, faturamento, ticket_medio')
      .gte('dia', somarDias(hoje, -(dias - 1)))
      .lte('dia', hoje)
      .order('dia');
    if (error) throw error;
    return data;
  }

  async maisVendidos(limite = 10): Promise<ProdutoVendido[]> {
    const { data, error } = await this.db
      .from('produtos_mais_vendidos')
      .select('produto_id, nome, unidades, faturamento')
      .order('unidades', { ascending: false })
      .order('faturamento', { ascending: false })
      .limit(limite);
    if (error) throw error;
    return data;
  }
}
