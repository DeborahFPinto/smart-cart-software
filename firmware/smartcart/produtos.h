// GERADO por tools/gerar_produtos_h.py a partir de produtos.json - não edite à mão.
// centavos = -1 -> preço não cadastrado.  nome vazio -> ainda sem nome.
// Várias tags podem apontar para o mesmo produto (mesmo "sku" no JSON).
#pragma once
#include <stdint.h>

struct Produto {
  const char* nome;
  int32_t centavos;
};
struct TagProduto {
  const char* epc;
  int16_t produto;  // índice em PRODUTOS
};

static const Produto PRODUTOS[] = {
    {"", -1},  // 0
    {"", -1},  // 1
    {"", -1},  // 2
    {"", -1},  // 3
    {"", -1},  // 4
    {"", -1},  // 5
    {"", -1},  // 6
    {"", -1},  // 7
    {"", -1},  // 8
    {"", -1},  // 9
    {"", -1},  // 10
};
static const int N_PRODUTOS = 11;

static const TagProduto TAGS_PRODUTOS[] = {
    {"E2004717D9B06426E1820113", 0},
    {"E2004717D9706426E17E010C", 1},
    {"E2004717DAF06426E196010B", 2},
    {"E2004717DA306426E18A010B", 3},
    {"E2004717DAB06426E192010C", 4},
    {"E2004717D9F06426E1860111", 5},
    {"E2004717DBB06426E1A2010E", 6},
    {"E2004717DB306426E19A0115", 7},
    {"E2004717DA706426E18E010B", 8},
    {"E28069150000402D9DF4D166", 9},
    {"E2004717D9306426E17A0109", 10},
};
static const int N_TAGS_PRODUTOS = 11;
