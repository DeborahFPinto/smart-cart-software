// Formato das linhas do banco (contrato: seção 4.2 do docs/PLANO_SOFTWARE.md). Dinheiro em centavos.

export interface Produto {
  id: number;
  sku: string;
  nome: string;
  preco: number;
  estoque: number;
  ativo: boolean;
  atualizado_em: string;
}

/** Campos que o admin edita num produto. */
export type ProdutoEdicao = Pick<Produto, 'sku' | 'nome' | 'preco' | 'estoque' | 'ativo'>;
