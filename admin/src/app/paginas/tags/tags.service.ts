import { inject, Injectable } from '@angular/core';
import { SupabaseService } from '../../core/supabase.service';
import { Tag, TagDesconhecida } from '../../core/tipos';

/** Tags (EPC -> produto) e tags lidas pelos carrinhos ainda sem cadastro. */
@Injectable({ providedIn: 'root' })
export class TagsService {
  private readonly db = inject(SupabaseService).db;

  async listar(): Promise<Tag[]> {
    const { data, error } = await this.db
      .from('tags')
      .select('epc, produto_id, criado_em, produtos(nome, sku)')
      .order('criado_em', { ascending: false });
    if (error) throw error;
    return data as unknown as Tag[];
  }

  async desconhecidas(): Promise<TagDesconhecida[]> {
    const { data, error } = await this.db
      .from('tags_desconhecidas')
      .select('epc, carrinho_id, visto_em')
      .order('visto_em', { ascending: false });
    if (error) throw error;
    return data;
  }

  async criar(epc: string, produtoId: number): Promise<void> {
    const { error } = await this.db.from('tags').insert({ epc, produto_id: produtoId });
    if (error) throw error;
  }

  async trocarProduto(epc: string, produtoId: number): Promise<void> {
    const { error } = await this.db.from('tags').update({ produto_id: produtoId }).eq('epc', epc);
    if (error) throw error;
  }

  async excluir(epc: string): Promise<void> {
    const { error } = await this.db.from('tags').delete().eq('epc', epc);
    if (error) throw error;
  }

  /** Grava a tag desconhecida no produto e tira da lista, numa transação (função SQL associar_tag). */
  async associar(epc: string, produtoId: number): Promise<void> {
    const { error } = await this.db.rpc('associar_tag', { p_epc: epc, p_produto: produtoId });
    if (error) throw error;
  }

  async descartar(epc: string): Promise<void> {
    const { error } = await this.db.from('tags_desconhecidas').delete().eq('epc', epc);
    if (error) throw error;
  }
}
