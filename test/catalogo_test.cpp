// Teste de PC (sem hardware) do catálogo (firmware/smartcart/catalogo.h) e do catálogo de reserva (produtos.h).
// Compilar e rodar:
//   g++ -std=c++17 -Wall -Wextra -I../firmware/smartcart catalogo_test.cpp -o catalogo_test && ./catalogo_test
//   (Windows sem g++: python -m ziglang c++ ... no lugar de g++)
#include <chrono>
#include <cstdio>
#include <string>

#include "carrinho.h"
#include "catalogo.h"
#include "produtos.h"

using catalogo::Catalogo;

static int falhas = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      printf("  FALHOU: %s (linha %d)\n", #cond, __LINE__); \
      falhas++;                                             \
    }                                                       \
  } while (0)

static uint8_t E[12];
static const uint8_t* epc(const char* hex) {
  catalogo::epcDoTexto(hex, E);
  return E;
}
static bool recusa(const char* json, const char* motivo) {
  Catalogo c;
  const bool ok = c.carregarTexto(json);
  if (ok || strcmp(c.erro(), motivo) != 0) {
    printf("  esperava recusar com \"%s\", veio %s \"%s\": %s\n", motivo, ok ? "OK" : "erro", c.erro(), json);
    return false;
  }
  return true;
}

// Fonte que entrega um byte por vez de uma string, como o arquivo da flash.
struct FonteDeTeste {
  const std::string& s;
  size_t i = 0;
  int ler() { return i < s.size() ? (uint8_t)s[i++] : -1; }
};

static const char* EXEMPLO =
    "{\"versao\": 7,\n"
    " \"produtos\": [{\"id\": 4, \"nome\": \"Feij\xC3\xA3o Carioca 1kg\", \"preco\": 849},\n"
    "              {\"id\": 1, \"nome\": \"Leite Integral 1L\", \"preco\": 549, \"estoque\": 60}],\n"
    " \"tags\": [{\"epc\": \"E2004717D9F06426E1860111\", \"produto\": 4},\n"
    "          {\"epc\": \"e2004717d9706426e17e010c\", \"produto\": 1},\n"
    "          {\"epc\": \"E2004717DBB06426E1A2010E\", \"produto\": 4}]}";

int main() {
  printf("1) JSON da rota /catalogo: produtos, tags, busca por EPC e por id, acentos\n");
  {
    Catalogo c;
    CHECK(c.carregarTexto(EXEMPLO));
    CHECK(c.carregado() && c.versao() == 7 && c.nProdutos() == 2 && c.nTags() == 3);
    CHECK(c.produtoDaTag(epc("E2004717D9F06426E1860111"), 12) == 4);
    CHECK(c.produtoDaTag(epc("E2004717D9706426E17E010C"), 12) == 1);  // EPC em minúsculas no JSON
    CHECK(c.produtoDaTag(epc("E2004717DBB06426E1A2010E"), 12) == 4);  // 2 tags do mesmo produto
    CHECK(c.produtoDaTag(epc("E2004717DBB06426E1A2010F"), 12) == catalogo::SEM_PRODUTO);
    CHECK(c.produtoDaTag(epc("E2004717DBB06426E1A2010E"), 8) == catalogo::SEM_PRODUTO);  // EPC de outro tamanho
    const catalogo::Produto* f = c.produto(4);
    CHECK(f && !strcmp(f->nome, "Feijao Carioca 1kg") && f->preco == 849);
    CHECK(c.produto(1) && c.produto(1)->preco == 549);
    CHECK(c.produto(2) == nullptr);
  }

  printf("2) catálogo de reserva (produtos.h) é válido\n");
  {
    Catalogo c;
    CHECK(c.carregarTexto(CATALOGO_RESERVA));
    CHECK(c.nProdutos() > 0 && c.nTags() > 0 && c.tagsDescartadas() == 0);
    if (!c.carregado()) printf("  erro: %s\n", c.erro());
  }

  printf("3) JSON inválido ou incompleto é recusado e o catálogo anterior continua\n");
  {
    Catalogo c;
    CHECK(c.carregarTexto(EXEMPLO));
    CHECK(!c.carregarTexto("{\"versao\": 8, \"produtos\": [], \"tags\": [}"));
    CHECK(c.versao() == 7 && c.nProdutos() == 2 && c.produtoDaTag(epc("E2004717D9F06426E1860111"), 12) == 4);
    CHECK(recusa("", "json cortado"));
    CHECK(recusa("   ", "json cortado"));
    CHECK(recusa("[]", "json invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [", "json cortado"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": []}", "faltam versao, produtos ou tags"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [], \"tags\": []} x", "sobra depois do json"));
    CHECK(recusa("{\"versao\": 1.5, \"produtos\": [], \"tags\": []}", "numero nao inteiro"));
    CHECK(recusa("{\"versao\": -1, \"produtos\": [], \"tags\": []}", "versao invalida"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"nome\": \"A\"}], \"tags\": []}", "produto com preco invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"nome\": \"A\", \"preco\": -5}], \"tags\": []}", "produto com preco invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 0, \"nome\": \"A\", \"preco\": 5}], \"tags\": []}", "produto com id invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"preco\": 5}], \"tags\": []}", "produto sem nome"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"nome\": \"A\", \"preco\": 5}, {\"id\": 1, \"nome\": \"B\", \"preco\": 6}], \"tags\": []}",
                 "produto repetido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [], \"tags\": [{\"epc\": \"E200\", \"produto\": 1}]}", "tag com epc invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [], \"tags\": [{\"epc\": \"G2004717D9F06426E1860111\", \"produto\": 1}]}",
                 "tag com epc invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [], \"tags\": [{\"epc\": \"E2004717D9F06426E1860111\"}]}", "tag com produto invalido"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"nome\": \"A\", \"preco\": 5}], \"tags\": [{\"epc\": "
                 "\"E2004717D9F06426E1860111\", \"produto\": 1}, {\"epc\": \"e2004717d9f06426e1860111\", \"produto\": 1}]}",
                 "tag repetida"));
    CHECK(recusa("{\"versao\": 1, \"produtos\": [{\"id\": 1, \"nome\": \"A\n\", \"preco\": 5}], \"tags\": []}", "json invalido"));
  }

  printf("4) vazio, chaves desconhecidas, escapes, nomes longos e tag de produto fora do catálogo\n");
  {
    Catalogo c;
    CHECK(c.carregarTexto("{\"versao\":0,\"produtos\":[],\"tags\":[]}") && c.nProdutos() == 0 && c.nTags() == 0);
    CHECK(c.carregarTexto(
        "{\"extra\": {\"a\": [1, true, null, \"x\", {\"b\": -2.5e3}]}, \"tags\": [{\"epc\": \"E2004717D9F06426E1860111\", "
        "\"produto\": 9, \"criado_em\": \"2026-12-04\"}, {\"epc\": \"E2004717D9706426E17E010C\", \"produto\": 3}], "
        "\"versao\": 12, \"produtos\": [{\"nome\": \"Caf\\u00e9 \\\"Forte\\\"\\/Tradicional com nome bem comprido\", "
        "\"preco\": 1890, \"id\": 3}]}"));
    CHECK(c.versao() == 12 && c.nProdutos() == 1);
    CHECK(c.nTags() == 1 && c.tagsDescartadas() == 1);  // a tag do produto 9 (fora do catálogo) foi descartada
    CHECK(c.produtoDaTag(epc("E2004717D9F06426E1860111"), 12) == catalogo::SEM_PRODUTO);
    const catalogo::Produto* p = c.produto(3);
    CHECK(p && !strcmp(p->nome, "Cafe \"Forte\"/Tradicional com n"));  // sem acento e cortado em 30
    CHECK(p && strlen(p->nome) == 30);
  }

  printf("5) limites do RNF09: 1000 produtos e 4000 tags (e um a mais é recusado)\n");
  {
    auto montar = [](int nP, int nT) {
      std::string s = "{\"versao\":3,\"produtos\":[";
      char b[96];
      for (int i = 1; i <= nP; i++) {
        snprintf(b, sizeof b, "%s{\"id\":%d,\"nome\":\"Produto de teste numero %d\",\"preco\":%d}", i > 1 ? "," : "", i, i, 500 + i);
        s += b;
      }
      s += "],\"tags\":[";
      for (int i = 0; i < nT; i++) {
        snprintf(b, sizeof b, "%s{\"epc\":\"E200%020X\",\"produto\":%d}", i ? "," : "", (unsigned)(i * 7919u), 1 + i % nP);
        s += b;
      }
      return s + "]}";
    };
    const std::string cheio = montar(1000, 4000);
    Catalogo c;
    FonteDeTeste fonte{cheio};
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(c.carregar(fonte));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(c.nProdutos() == 1000 && c.nTags() == 4000);
    printf("   JSON de %u KB; na memória: %u KB; %.1f ms no PC\n", (unsigned)(cheio.size() / 1024), (unsigned)(c.bytes() / 1024), ms);
    CHECK(c.bytes() <= 110 * 1024);
    char hex[32];
    snprintf(hex, sizeof hex, "E200%020X", 3999u * 7919u);
    CHECK(c.produtoDaTag(epc(hex), 12) == 1 + 3999 % 1000);
    CHECK(c.produto(1000) && c.produto(1000)->preco == 1500);
    CHECK(recusa(montar(1001, 1).c_str(), "produtos demais"));
    CHECK(recusa(montar(10, 4001).c_str(), "tags demais"));
  }

  printf("6) troca de catálogo com o carrinho cheio: as linhas mantêm o id; nome e preço passam a ser os novos\n");
  {
    Catalogo c;
    CHECK(c.carregarTexto(EXEMPLO));
    carrinho::Carrinho cart;
    const uint8_t* feijao1 = epc("E2004717D9F06426E1860111");
    cart.leitura(feijao1, 12, c.produtoDaTag(feijao1, 12), 1000);
    const uint8_t* feijao2 = epc("E2004717DBB06426E1A2010E");
    cart.leitura(feijao2, 12, c.produtoDaTag(feijao2, 12), 1100);
    const uint8_t* leite = epc("E2004717D9706426E17E010C");
    cart.leitura(leite, 12, c.produtoDaTag(leite, 12), 1200);
    CHECK(cart.nLinhas() == 2);  // as 2 tags do feijão viram uma linha (agrupadas pelo id 4)
    int linhaFeijao = -1, linhaLeite = -1;
    for (int i = 0; i < carrinho::MAX_LINHAS; i++) {
      if (cart.linhas[i].usada && cart.linhas[i].produto == 4) linhaFeijao = i;
      if (cart.linhas[i].usada && cart.linhas[i].produto == 1) linhaLeite = i;
    }
    CHECK(linhaFeijao >= 0 && cart.linhas[linhaFeijao].qtd == 2 && linhaLeite >= 0);

    // catálogo novo: o feijão mudou de preço e o leite saiu (desativado no admin)
    CHECK(c.carregarTexto("{\"versao\":8,\"produtos\":[{\"id\":4,\"nome\":\"Feijao Carioca 1kg\",\"preco\":999}],"
                          "\"tags\":[{\"epc\":\"E2004717D9F06426E1860111\",\"produto\":4},"
                          "{\"epc\":\"E2004717DBB06426E1A2010E\",\"produto\":4}]}"));
    CHECK(cart.linhas[linhaFeijao].produto == 4 && c.produto(4)->preco == 999);  // preço novo
    CHECK(cart.linhas[linhaLeite].produto == 1 && c.produto(1) == nullptr);       // "Indisponivel" na tela
    CHECK(cart.nLinhas() == 2);  // nada saiu do carrinho por causa da troca
  }

  printf("\n%s (%d falha(s))\n", falhas ? "REPROVADO" : "OK", falhas);
  return falhas ? 1 : 0;
}
