import { inject, Injectable } from '@angular/core';
import { SupabaseService } from '../../core/supabase.service';
import { Produto, ProdutoEdicao } from '../../core/tipos';

/** Acesso à tabela produtos. Erros do banco são lançados (use mensagemDeErro para mostrar). */
@Injectable({ providedIn: 'root' })
export class ProdutosService {
  private readonly db = inject(SupabaseService).db;

  async listar(): Promise<Produto[]> {
    const { data, error } = await this.db
      .from('produtos')
      .select('id, sku, nome, preco, estoque, ativo, atualizado_em')
      .order('nome');
    if (error) throw error;
    return data;
  }

  async criar(p: ProdutoEdicao): Promise<void> {
    const { error } = await this.db.from('produtos').insert(p);
    if (error) throw error;
  }

  async atualizar(id: number, p: ProdutoEdicao): Promise<void> {
    const { error } = await this.db.from('produtos').update(p).eq('id', id);
    if (error) throw error;
  }

  /** Versão do catálogo que os carrinhos baixam (sobe quando muda nome, preço, ativo ou tag). */
  async versaoCatalogo(): Promise<number | null> {
    const { data, error } = await this.db.from('catalogo').select('versao').eq('id', 1).maybeSingle();
    if (error) throw error;
    return data?.versao ?? null;
  }
}
