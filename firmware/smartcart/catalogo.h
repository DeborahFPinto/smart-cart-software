// catalogo.h
// Catálogo de produtos do carrinho (C++ puro, sem Arduino -> testável no PC). RF04, RNF09.
//
// FORMATO: o mesmo JSON da rota GET /catalogo da API (docs/API.md):
//   {"versao": 7, "produtos": [{"id": 1, "nome": "Leite Integral 1L", "preco": 549}, ...],
//    "tags": [{"epc": "E2004717D9706426E17E010C", "produto": 1}, ...]}
// Chaves em qualquer ordem; chaves desconhecidas são ignoradas. Preço em centavos.
//
// LEITURA AOS POUCOS: o leitor de JSON pede um byte de cada vez a uma "fonte" (texto na memória ou arquivo da
// LittleFS), sem montar o JSON inteiro na RAM (4000 tags dão ~230 KB de JSON; o ESP32 desta placa não tem PSRAM).
// Na memória ficam só os dados: produto = 40 bytes, tag = 16 bytes (EPC em 12 bytes binários). Com os limites
// MAX_PRODUTOS/MAX_TAGS isso dá ~104 KB.
//
// TUDO OU NADA: carregar() só troca o conteúdo se o JSON inteiro for válido; se não, mantém o catálogo anterior e
// erro() diz o motivo. Produtos e tags ficam ordenados (por id e por EPC) para a busca binária.
// Nomes passam por foldAscii (a fonte da tela não tem acentos) e são cortados em 30 caracteres.
// Tag que aponta para um produto que não está no catálogo (ex.: produto inativo) é descartada.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "texto.h"

namespace catalogo {

constexpr size_t MAX_PRODUTOS = 1000;
constexpr size_t MAX_TAGS = 4000;
constexpr size_t NOME_MAX = 30;           // caracteres que cabem numa linha da tela
constexpr size_t EPC_BYTES = 12;          // EPC de 96 bits
constexpr int32_t SEM_PRODUTO = -1;       // o mesmo valor de carrinho::SEM_PRODUTO
constexpr int64_t PRECO_MAX = 100000000;  // R$ 1.000.000,00

struct Produto {
  int32_t id;
  int32_t preco;  // centavos
  char nome[NOME_MAX + 1];
};

struct Tag {
  uint8_t epc[EPC_BYTES];
  int32_t produto;  // id do produto
};

// "AABB..." (24 dígitos hexadecimais, maiúsculos ou minúsculos) -> 12 bytes. false se não for um EPC válido.
inline bool epcDoTexto(const char* s, uint8_t out[EPC_BYTES]) {
  auto dig = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (size_t i = 0; i < EPC_BYTES; i++) {
    const int a = dig(s[2 * i]), b = (a < 0) ? -1 : dig(s[2 * i + 1]);
    if (a < 0 || b < 0) return false;
    out[i] = (uint8_t)(a << 4 | b);
  }
  return s[2 * EPC_BYTES] == '\0';
}

// Fonte de bytes que está toda na memória (testes e catálogo de reserva). ler() = próximo byte ou -1 no fim.
struct FonteTexto {
  const char* p;
  size_t n;
  size_t i = 0;
  FonteTexto(const char* s, size_t len) : p(s), n(len) {}
  int ler() { return i < n ? (uint8_t)p[i++] : -1; }
};

// Dados lidos, antes de entrarem no catálogo.
struct Dados {
  uint32_t versao = 0;
  std::vector<Produto> produtos;
  std::vector<Tag> tags;
};

// Leitor de JSON só para o formato do catálogo. Fonte: qualquer tipo com int ler() (byte ou -1 no fim).
template <class Fonte>
class Leitor {
 public:
  explicit Leitor(Fonte& f) : f_(f) { prox(); }
  const char* erro = nullptr;  // motivo da falha (mensagem curta, sem acento)

  bool ler(Dados& d) {
    bool temVersao = false, temProdutos = false, temTags = false;
    const bool ok = objeto([&](const char* chave) {
      if (!strcmp(chave, "versao")) {
        int64_t v;
        if (!inteiro(v)) return false;
        if (v < 0 || v > 0xFFFFFFFFLL) return falha("versao invalida");
        d.versao = (uint32_t)v;
        return temVersao = true;
      }
      if (!strcmp(chave, "produtos")) return (temProdutos = true) && lista([&] { return produto(d); });
      if (!strcmp(chave, "tags")) return (temTags = true) && lista([&] { return tag(d); });
      return pular(0);
    });
    if (!ok) return false;
    espacos();
    if (c_ != -1) return falha("sobra depois do json");
    if (!temVersao || !temProdutos || !temTags) return falha("faltam versao, produtos ou tags");
    return true;
  }

 private:
  Fonte& f_;
  int c_;  // próximo byte (-1 = fim)

  void prox() { c_ = f_.ler(); }
  bool falha(const char* m) {
    if (!erro) erro = m;
    return false;
  }
  void espacos() {
    while (c_ == ' ' || c_ == '\n' || c_ == '\r' || c_ == '\t') prox();
  }
  bool espera(int ch) {
    espacos();
    if (c_ != ch) return falha(c_ < 0 ? "json cortado" : "json invalido");
    prox();
    return true;
  }

  // Texto entre aspas. Guarda até cap-1 bytes (UTF-8) em out; o resto é lido e descartado.
  // *total = tamanho completo em bytes. Escapes \" \\ \/ \uXXXX viram o caractere; \b \f \n \r \t viram espaço.
  bool texto(char* out, size_t cap, size_t* total = nullptr) {
    espacos();
    if (c_ != '"') return falha(c_ < 0 ? "json cortado" : "json invalido");
    prox();
    size_t o = 0, tot = 0;
    auto poe = [&](uint32_t b) {
      if (o + 1 < cap) out[o++] = (char)b;
      tot++;
    };
    while (c_ != '"') {
      if (c_ < 0) return falha("json cortado");
      if (c_ < 0x20) return falha("json invalido");
      if (c_ != '\\') {
        poe((uint32_t)c_);
        prox();
        continue;
      }
      prox();
      if (c_ == '"' || c_ == '\\' || c_ == '/') {
        poe((uint32_t)c_);
      } else if (c_ == 'b' || c_ == 'f' || c_ == 'n' || c_ == 'r' || c_ == 't') {
        poe(' ');
      } else if (c_ == 'u') {
        uint32_t cp = 0;
        for (int k = 0; k < 4; k++) {
          prox();
          const int h = (c_ >= '0' && c_ <= '9') ? c_ - '0'
                        : (c_ >= 'a' && c_ <= 'f') ? c_ - 'a' + 10
                        : (c_ >= 'A' && c_ <= 'F') ? c_ - 'A' + 10 : -1;
          if (h < 0) return falha("json invalido");
          cp = cp * 16 + (uint32_t)h;
        }
        if (cp < 0x20) {
          poe(' ');
        } else if (cp < 0x80) {
          poe(cp);
        } else if (cp < 0x800) {  // UTF-8 de 2 bytes (é o caso de todos os acentos do português)
          poe(0xC0 | cp >> 6);
          poe(0x80 | (cp & 0x3F));
        } else {
          poe(0xE0 | cp >> 12);
          poe(0x80 | ((cp >> 6) & 0x3F));
          poe(0x80 | (cp & 0x3F));
        }
      } else {
        return falha("json invalido");
      }
      prox();
    }
    prox();  // aspas finais
    if (cap) out[o] = '\0';
    if (total) *total = tot;
    return true;
  }

  // Número inteiro (o contrato só tem inteiros: id, preço em centavos, versão).
  bool inteiro(int64_t& v) {
    espacos();
    const bool neg = c_ == '-';
    if (neg) prox();
    if (c_ < '0' || c_ > '9') return falha("numero invalido");
    v = 0;
    int digitos = 0;
    while (c_ >= '0' && c_ <= '9') {
      if (++digitos > 15) return falha("numero grande demais");
      v = v * 10 + (c_ - '0');
      prox();
    }
    if (c_ == '.' || c_ == 'e' || c_ == 'E') return falha("numero nao inteiro");
    if (neg) v = -v;
    return true;
  }

  // Pula um valor qualquer (chave desconhecida).
  bool pular(int profundidade) {
    if (profundidade > 16) return falha("json fundo demais");
    espacos();
    if (c_ == '"') {
      char nada[1];
      return texto(nada, 1);
    }
    if (c_ == '{') return objeto([&](const char*) { return pular(profundidade + 1); });
    if (c_ == '[') return lista([&] { return pular(profundidade + 1); });
    bool algum = false;  // número, true, false ou null
    while ((c_ >= '0' && c_ <= '9') || (c_ >= 'a' && c_ <= 'z') || c_ == '-' || c_ == '+' || c_ == '.' || c_ == 'E') {
      prox();
      algum = true;
    }
    return algum || falha(c_ < 0 ? "json cortado" : "json invalido");
  }

  // { "chave": valor, ... } -> campo(chave) lê cada valor. Chave longa demais chega como "" (desconhecida).
  template <class F>
  bool objeto(F&& campo) {
    if (!espera('{')) return false;
    espacos();
    if (c_ == '}') {
      prox();
      return true;
    }
    for (;;) {
      char chave[16];
      size_t n = 0;
      if (!texto(chave, sizeof chave, &n)) return false;
      if (n >= sizeof chave) chave[0] = '\0';
      if (!espera(':') || !campo(chave)) return false;
      espacos();
      if (c_ == '}') {
        prox();
        return true;
      }
      if (!espera(',')) return false;
    }
  }

  // [ valor, ... ] -> item() lê cada valor.
  template <class F>
  bool lista(F&& item) {
    if (!espera('[')) return false;
    espacos();
    if (c_ == ']') {
      prox();
      return true;
    }
    for (;;) {
      if (!item()) return false;
      espacos();
      if (c_ == ']') {
        prox();
        return true;
      }
      if (!espera(',')) return false;
    }
  }

  bool produto(Dados& d) {
    if (d.produtos.size() >= MAX_PRODUTOS) return falha("produtos demais");
    Produto p{};
    int64_t id = -1, preco = -1;
    bool temNome = false;
    char bruto[NOME_MAX * 4 + 1];  // UTF-8: até 4 bytes por caractere
    const bool ok = objeto([&](const char* chave) {
      if (!strcmp(chave, "id")) return inteiro(id);
      if (!strcmp(chave, "preco")) return inteiro(preco);
      if (!strcmp(chave, "nome")) return (temNome = true) && texto(bruto, sizeof bruto);
      return pular(1);
    });
    if (!ok) return false;
    if (id < 1 || id > INT32_MAX) return falha("produto com id invalido");
    if (preco < 0 || preco > PRECO_MAX) return falha("produto com preco invalido");
    if (!temNome) return falha("produto sem nome");
    p.id = (int32_t)id;
    p.preco = (int32_t)preco;
    foldAscii(bruto, p.nome, sizeof p.nome);
    d.produtos.push_back(p);
    return true;
  }

  bool tag(Dados& d) {
    if (d.tags.size() >= MAX_TAGS) return falha("tags demais");
    Tag t{};
    int64_t produto = -1;
    bool temEpc = false, epcOk = false;
    const bool ok = objeto([&](const char* chave) {
      if (!strcmp(chave, "produto")) return inteiro(produto);
      if (!strcmp(chave, "epc")) {
        char s[2 * EPC_BYTES + 2];
        size_t n = 0;
        if (!texto(s, sizeof s, &n)) return false;
        temEpc = true;
        epcOk = n == 2 * EPC_BYTES && epcDoTexto(s, t.epc);
        return true;
      }
      return pular(1);
    });
    if (!ok) return false;
    if (!temEpc || !epcOk) return falha("tag com epc invalido");
    if (produto < 1 || produto > INT32_MAX) return falha("tag com produto invalido");
    t.produto = (int32_t)produto;
    d.tags.push_back(t);
    return true;
  }
};

class Catalogo {
 public:
  // Lê o catálogo de uma fonte. Só troca o conteúdo se tudo estiver certo (senão mantém o anterior).
  template <class Fonte>
  bool carregar(Fonte& fonte) {
    Dados d;
    Leitor<Fonte> leitor(fonte);
    if (!leitor.ler(d)) {
      erro_ = leitor.erro;
      return false;
    }
    std::sort(d.produtos.begin(), d.produtos.end(), [](const Produto& a, const Produto& b) { return a.id < b.id; });
    for (size_t i = 1; i < d.produtos.size(); i++)
      if (d.produtos[i].id == d.produtos[i - 1].id) {
        erro_ = "produto repetido";
        return false;
      }
    std::sort(d.tags.begin(), d.tags.end(), [](const Tag& a, const Tag& b) { return memcmp(a.epc, b.epc, EPC_BYTES) < 0; });
    for (size_t i = 1; i < d.tags.size(); i++)
      if (!memcmp(d.tags[i].epc, d.tags[i - 1].epc, EPC_BYTES)) {
        erro_ = "tag repetida";
        return false;
      }
    const size_t antes = d.tags.size();
    d.tags.erase(std::remove_if(d.tags.begin(), d.tags.end(),
                                [&](const Tag& t) { return !acharProduto(d.produtos, t.produto); }),
                 d.tags.end());
    d.produtos.shrink_to_fit();
    d.tags.shrink_to_fit();

    produtos_.swap(d.produtos);  // o catálogo anterior sai junto com d
    tags_.swap(d.tags);
    versao_ = d.versao;
    descartadas_ = antes - tags_.size();
    carregado_ = true;
    erro_ = nullptr;
    return true;
  }

  bool carregarTexto(const char* json) {
    FonteTexto f(json, strlen(json));
    return carregar(f);
  }

  // Id do produto da tag, ou SEM_PRODUTO se ela não está no catálogo (ou não é um EPC de 96 bits).
  int32_t produtoDaTag(const uint8_t* epc, size_t len) const {
    if (len != EPC_BYTES) return SEM_PRODUTO;
    const auto it = std::lower_bound(tags_.begin(), tags_.end(), epc,
                                     [](const Tag& t, const uint8_t* e) { return memcmp(t.epc, e, EPC_BYTES) < 0; });
    return (it != tags_.end() && !memcmp(it->epc, epc, EPC_BYTES)) ? it->produto : SEM_PRODUTO;
  }

  // Produto pelo id, ou nullptr se ele não está no catálogo (ex.: foi desativado depois de entrar no carrinho).
  const Produto* produto(int32_t id) const { return acharProduto(produtos_, id); }

  bool carregado() const { return carregado_; }
  const char* erro() const { return erro_ ? erro_ : ""; }
  uint32_t versao() const { return versao_; }
  size_t nProdutos() const { return produtos_.size(); }
  size_t nTags() const { return tags_.size(); }
  size_t tagsDescartadas() const { return descartadas_; }  // tags de produto fora do catálogo, no último carregar()
  size_t bytes() const { return produtos_.capacity() * sizeof(Produto) + tags_.capacity() * sizeof(Tag); }

 private:
  std::vector<Produto> produtos_;
  std::vector<Tag> tags_;
  uint32_t versao_ = 0;
  size_t descartadas_ = 0;
  bool carregado_ = false;
  const char* erro_ = nullptr;

  static const Produto* acharProduto(const std::vector<Produto>& v, int32_t id) {
    const auto it = std::lower_bound(v.begin(), v.end(), id, [](const Produto& p, int32_t i) { return p.id < i; });
    return (it != v.end() && it->id == id) ? &*it : nullptr;
  }
};

}  // namespace catalogo
