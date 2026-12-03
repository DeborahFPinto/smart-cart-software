// Teste de PC (sem hardware) da lógica do carrinho (firmware/smartcart/carrinho.h).
// Compilar e rodar:
//   g++ -std=c++17 -Wall -Wextra -I../firmware/smartcart carrinho_test.cpp -o carrinho_test && ./carrinho_test
//   (Windows sem g++: python -m ziglang c++ ... no lugar de g++)
#include <cstdio>

#include "carrinho.h"

using namespace carrinho;

static int falhas = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      printf("  FALHOU: %s (linha %d)\n", #cond, __LINE__); \
      falhas++;                                             \
    }                                                       \
  } while (0)

static uint8_t E[16][12];
static const uint8_t* epc(int n) {
  E[n][0] = 0xE2;
  E[n][11] = (uint8_t)n;
  return E[n];
}
static Evento ler(Carrinho& c, int tag, int produto, uint32_t t) { return c.leitura(epc(tag), 12, produto, t); }
// roda tick() até não sobrar evento; devolve quantos eventos de remoção automática houve
static int ticks(Carrinho& c, uint32_t t) {
  int n = 0;
  for (Evento e = c.tick(t); e.tipo != EV_NADA; e = c.tick(t)) n += e.tipo == EV_AUTO_REMOVIDO;
  return n;
}
static int linhaDoProduto(const Carrinho& c, int produto) {
  for (int i = 0; i < MAX_LINHAS; i++)
    if (c.linhas[i].usada && c.linhas[i].produto == produto) return i;
  return -1;
}

int main() {
  printf("1) uma leitura adiciona; leituras seguidas não duplicam\n");
  {
    Carrinho c;
    const Evento e = ler(c, 1, 0, 1000);
    CHECK(e.tipo == EV_ADICIONADO && e.novaLinha && e.qtd == 1);
    for (uint32_t t = 1050; t < 5000; t += 50) CHECK(ler(c, 1, 0, t).tipo == EV_NADA);
    CHECK(c.nLinhas() == 1 && c.unidades() == 1);
  }

  printf("2) duas tags do mesmo produto = 1 linha com quantidade 2; sem cadastro = 1 linha por tag\n");
  {
    Carrinho c;
    ler(c, 1, 5, 1000);
    const Evento e = ler(c, 2, 5, 1100);
    CHECK(e.tipo == EV_ADICIONADO && !e.novaLinha && e.qtd == 2);
    ler(c, 3, SEM_PRODUTO, 1200);
    ler(c, 4, SEM_PRODUTO, 1300);
    CHECK(c.nLinhas() == 3 && c.unidades() == 4);
  }

  printf("3) remoção automática exatamente em ausenciaMs (e não antes)\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 7000;
    ler(c, 1, 0, 1000);
    CHECK(ticks(c, 7999) == 0 && c.unidades() == 1);
    const Evento e = c.tick(8000);
    CHECK(e.tipo == EV_AUTO_REMOVIDO && e.linhaRemovida && e.qtd == 0 && e.ausenteMs == 7000);
    CHECK(c.nLinhas() == 0);
    printf("   ...e volta na próxima leitura\n");
    CHECK(ler(c, 1, 0, 9000).tipo == EV_ADICIONADO && c.unidades() == 1);
  }

  printf("4) leitura intermitente com lacunas < ausenciaMs não remove\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 5000;
    uint32_t t = 1000;
    for (int i = 0; i < 20; i++, t += 4900) {
      ler(c, 1, 0, t);
      CHECK(ticks(c, t + 4899) == 0);
    }
    CHECK(c.unidades() == 1);
  }

  printf("5) produto agrupado perde 1 por tag que some; a linha só fecha no 0\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 5000;
    ler(c, 1, 2, 1000);
    ler(c, 2, 2, 1000);
    for (uint32_t t = 1000; t <= 6500; t += 100) ler(c, 2, 2, t);  // tag 2 continua sendo lida
    CHECK(ticks(c, 6500) == 1);
    const int l = linhaDoProduto(c, 2);
    CHECK(l >= 0 && c.linhas[l].qtd == 1);
    for (uint32_t t = 6600; t <= 9000; t += 100) ler(c, 2, 2, t);
    CHECK(ticks(c, 14100) == 1 && c.nLinhas() == 0);
  }

  printf("6) + / - ajustam a quantidade; - com 1 não faz nada (a tela pergunta)\n");
  {
    Carrinho c;
    ler(c, 1, 0, 1000);
    const int l = linhaDoProduto(c, 0);
    CHECK(c.mais(l, 1100).qtd == 2);
    CHECK(c.mais(l, 1200).qtd == 3);
    CHECK(c.menos(l, 1300).qtd == 2);
    CHECK(c.menos(l, 1400).qtd == 1);
    CHECK(c.menos(l, 1500).tipo == EV_NADA && c.linhas[l].qtd == 1);
  }

  printf("7) remoção manual: tag continua no cesto -> ignorada; some por ausenciaMs -> volta a valer\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 5000;
    ler(c, 1, 0, 1000);
    const Evento e = c.removerLinha(linhaDoProduto(c, 0));
    CHECK(e.tipo == EV_REMOVIDO && c.nLinhas() == 0);
    uint32_t t = 1100;
    for (; t < 10000; t += 100) {  // continua sendo lida: não volta
      CHECK(ler(c, 1, 0, t).tipo == EV_NADA);
      ticks(c, t);
    }
    CHECK(c.nLinhas() == 0);
    ticks(c, t + 5000);  // ficou 5 s sem leitura: saiu do cesto
    CHECK(ler(c, 1, 0, t + 5100).tipo == EV_ADICIONADO);
  }

  printf("8) limpar() (pagamento) ignora tudo que continua no cesto\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 5000;
    ler(c, 1, 0, 1000);
    ler(c, 2, 1, 1000);
    c.limpar();
    CHECK(c.nLinhas() == 0);
    CHECK(ler(c, 1, 0, 2000).tipo == EV_NADA && ler(c, 2, 1, 2000).tipo == EV_NADA);
    ticks(c, 7100);
    CHECK(ler(c, 1, 0, 7200).tipo == EV_ADICIONADO);
  }

  printf("9) autoRemover = false: nunca remove sozinho\n");
  {
    Carrinho c;
    c.cfg.autoRemover = false;
    ler(c, 1, 0, 1000);
    CHECK(ticks(c, 1000000) == 0 && c.unidades() == 1);
  }

  printf("10) '-' manual + tag que some zera a linha: a outra tag (ainda lida) volta sozinha\n");
  {
    Carrinho c;
    c.cfg.ausenciaMs = 5000;
    ler(c, 1, 3, 1000);
    ler(c, 2, 3, 1000);
    const int l = linhaDoProduto(c, 3);
    c.menos(l, 1100);  // qtd 1, mas as 2 tags ainda contam como no carrinho
    for (uint32_t t = 1000; t <= 6100; t += 100) ler(c, 2, 3, t);
    CHECK(ticks(c, 6100) == 1 && c.nLinhas() == 0);  // tag 1 sumiu -> qtd 0 -> linha fecha
    const Evento e = ler(c, 2, 3, 6600);
    CHECK(e.tipo == EV_ADICIONADO && e.novaLinha && c.unidades() == 1);
  }

  printf("11) tabela de tags cheia: recicla a mais antiga fora do carrinho\n");
  {
    Carrinho c;
    uint8_t e[12] = {0xE2};
    for (int i = 0; i < MAX_TAGS + 10; i++) {
      e[10] = (uint8_t)(i >> 8);
      e[11] = (uint8_t)i;
      c.leitura(e, 12, SEM_PRODUTO, 1000 + i);
      if (i < MAX_TAGS) c.removerLinha(linhaDoProduto(c, SEM_PRODUTO));  // tira do carrinho
    }
    CHECK(c.nLinhas() == 10);
  }

  printf("\n%s (%d falha(s))\n", falhas ? "REPROVADO" : "OK", falhas);
  return falhas ? 1 : 0;
}
