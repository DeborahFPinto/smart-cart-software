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

/** Tag cadastrada, com o produto dela. */
export interface Tag {
  epc: string;
  produto_id: number;
  criado_em: string;
  produtos: { nome: string; sku: string } | null;
}

/** Tag lida por um carrinho que ainda não está em tags (fluxo de cadastro sem cabo USB). */
export interface TagDesconhecida {
  epc: string;
  carrinho_id: string | null;
  visto_em: string;
}

export type StatusVenda = 'aguardando' | 'pago' | 'cancelado' | 'expirado';

export interface Venda {
  id: string;
  carrinho_id: string;
  status: StatusVenda;
  total: number;
  criado_em: string;
  pago_em: string | null;
  asaas_payment_id: string | null;
}

export interface VendaItem {
  produto_id: number;
  qtd: number;
  preco_unit: number;
  produtos: { nome: string; sku: string } | null;
}

export interface Carrinho {
  id: string;
  ultimo_contato: string | null;
  bateria: number | null;
  fw: string | null;
}
