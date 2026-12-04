// Mensagens de erro do banco (PostgREST / Postgres) em português, para mostrar ao admin.

interface ErroBanco {
  code?: string;
  message?: string;
  details?: string;
}

export function mensagemDeErro(e: unknown): string {
  const err = (e ?? {}) as ErroBanco;
  const msg = err.message ?? String(e);
  if (/Failed to fetch|NetworkError|Load failed/i.test(msg)) {
    return 'Sem conexão com o servidor. Confira a internet e tente de novo.';
  }
  switch (err.code) {
    case '23505': // unique_violation
      if (/sku/i.test(msg + (err.details ?? ''))) return 'Já existe um produto com esse SKU.';
      if (/epc|tags_pkey/i.test(msg + (err.details ?? ''))) return 'Essa tag já está cadastrada.';
      return 'Já existe um registro com esses dados.';
    case '23503': // foreign_key_violation
      return 'Não é possível: há outros registros (vendas ou tags) ligados a este.';
    case '23514': // check_violation
      if (/nome/i.test(msg)) return 'O nome precisa ter de 1 a 30 caracteres.';
      if (/epc/i.test(msg)) return 'O EPC precisa ter 24 caracteres hexadecimais.';
      return 'Algum valor está fora do permitido.';
    case 'PGRST202': // função não existe no banco
    case '42883':
      return 'O banco ainda não tem esta função: aplique as migrations (tools/aplicar_migrations.py).';
    case '42501': // insufficient_privilege (RLS)
    case 'PGRST301': // JWT expirado
    case 'PGRST303':
      return 'Sua sessão expirou. Saia e entre de novo.';
  }
  return 'Erro: ' + msg;
}
