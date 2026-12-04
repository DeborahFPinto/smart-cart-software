// Teste de PC (sem hardware) da máquina de estados do pagamento (firmware/smartcart/pagamento.h).
// Compilar e rodar:
//   g++ -std=c++17 -Wall -Wextra -I../firmware/smartcart pagamento_test.cpp -o pagamento_test && ./pagamento_test
//   (Windows sem g++: python -m ziglang c++ ... no lugar de g++)
#include <cstdio>
#include <string>

#include "pagamento.h"

using namespace pagamento;

static int falhas = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      printf("  FALHOU: %s (linha %d)\n", #cond, __LINE__); \
      falhas++;                                             \
    }                                                       \
  } while (0)

static uint32_t semente = 1;
static uint32_t aleatorio() {
  semente = semente * 1664525u + 1013904223u;
  return semente;
}

static const char* PIX = "00020101021226820014br.gov.bcb.pix2560pix.asaas.com/qr/cobv/abc5204000053039865802BR6304ABCD";

// Leva até AGUARDANDO (venda "v1", R$ 13,98) e devolve o instante.
static uint32_t aguardando(Pagamento& p, uint32_t t = 1000) {
  CHECK(p.finalizar(t) == CRIAR);
  CHECK(p.respostaCriar(t + 800, 200, "aguardando", "v1", 1398, PIX, "") == NADA);
  CHECK(p.estado() == AGUARDANDO);
  return t + 800;
}

int main() {
  printf("1) sessão: UUID v4\n");
  {
    char u[37];
    const uint32_t r[4] = {0x01234567, 0x89abcdef, 0xffffffff, 0x00000000};
    uuidV4(r, u);
    CHECK(strlen(u) == 36 && u[8] == '-' && u[13] == '-' && u[18] == '-' && u[23] == '-');
    CHECK(u[14] == '4');                                                          // versão 4
    CHECK(u[19] == '8' || u[19] == '9' || u[19] == 'a' || u[19] == 'b');        // variante RFC 4122
    printf("   %s\n", u);
  }

  printf("2) caminho feliz: gerar PIX, consultar a cada 3 s, pago, tela por 3,5 s, carrinho limpo\n");
  {
    Pagamento p(aleatorio);
    CHECK(p.estado() == OCIOSO);
    const uint32_t t = aguardando(p);
    CHECK(!strcmp(p.venda(), "v1") && p.valor() == 1398 && !strcmp(p.pix(), PIX));
    CHECK(p.tick(t + 2999) == NADA);
    CHECK(p.tick(t + 3000) == CONSULTAR);
    CHECK(p.tick(t + 3500) == NADA);  // um GET de cada vez
    CHECK(p.respostaConsulta(t + 3600, "v1", 200, "aguardando") == NADA);
    CHECK(p.tick(t + 6599) == NADA && p.tick(t + 6600) == CONSULTAR);
    CHECK(p.respostaConsulta(t + 6700, "v1", 200, "pago") == LIMPAR_CARRINHO);
    CHECK(p.estado() == PAGO);
    CHECK(p.tick(t + 6700 + 3499) == NADA && p.estado() == PAGO);
    CHECK(p.tick(t + 6700 + 3500) == NADA && p.estado() == OCIOSO);
    CHECK(p.tomarMotivo() == M_NENHUM);
  }

  printf("3) cancelar no QR: DELETE e volta para a lista; se já tinha pago, vale o pagamento\n");
  {
    Pagamento p(aleatorio);
    const uint32_t t = aguardando(p);
    CHECK(p.cancelar(t + 100) == CANCELAR && p.estado() == CANCELANDO);
    CHECK(p.tick(t + 5000) == NADA);  // não consulta mais
    CHECK(p.respostaCancelar(t + 900, "v1", 200, "cancelado") == NADA && p.estado() == OCIOSO);
    CHECK(p.tomarMotivo() == M_CLIENTE && p.tomarMotivo() == M_NENHUM);

    aguardando(p, 20000);
    CHECK(p.cancelar(21000) == CANCELAR);
    CHECK(p.respostaCancelar(21500, "v1", 409, "pago") == LIMPAR_CARRINHO && p.estado() == PAGO);
  }

  printf("4) cancelar enquanto gera o PIX: espera o POST e cancela o que foi criado\n");
  {
    Pagamento p(aleatorio);
    CHECK(p.finalizar(0) == CRIAR);
    CHECK(p.cancelar(100) == NADA && p.estado() == CANCELANDO);
    CHECK(p.respostaCriar(900, 200, "aguardando", "v9", 500, PIX, "") == CANCELAR);
    CHECK(!strcmp(p.venda(), "v9"));
    CHECK(p.respostaCancelar(1500, "v9", 200, "cancelado") == NADA && p.estado() == OCIOSO);
    CHECK(p.tomarMotivo() == M_CLIENTE);
    CHECK(p.finalizar(2000) == CRIAR);
    CHECK(p.cancelar(2100) == NADA);
    CHECK(p.respostaCriar(2900, -1, "", "", 0, "", "") == NADA && p.estado() == OCIOSO);  // nada foi criado
  }

  printf("5) carrinho mudou com o QR na tela: cancela a cobrança e avisa\n");
  {
    Pagamento p(aleatorio);
    const uint32_t t = aguardando(p);
    CHECK(p.tick(t + 3000) == CONSULTAR);                  // um GET em andamento...
    CHECK(p.carrinhoMudou(t + 3100) == CANCELAR);          // ...e o cliente põe um item
    CHECK(p.respostaConsulta(t + 3200, "v1", 200, "aguardando") == NADA && p.estado() == CANCELANDO);
    CHECK(p.respostaCancelar(t + 3500, "v1", 200, "cancelado") == NADA && p.estado() == OCIOSO);
    CHECK(p.tomarMotivo() == M_CARRINHO_MUDOU);
    CHECK(p.carrinhoMudou(t + 4000) == NADA && p.estado() == OCIOSO);  // sem pagamento: nada a fazer
  }

  printf("6) erros ao gerar: rede (mesma sessão), 502 (sessão nova), 409 (mensagem, só voltar)\n");
  {
    Pagamento p(aleatorio);
    CHECK(p.finalizar(0) == CRIAR);
    const std::string s1 = p.sessao();
    CHECK(p.respostaCriar(8000, -1, "", "", 0, "", "") == NADA);
    CHECK(p.estado() == ERRO && p.erro() == E_REDE && p.podeTentarDeNovo());
    CHECK(!strcmp(p.mensagem(), "Sem conexao"));
    CHECK(p.tentarDeNovo(9000) == CRIAR && p.sessao() == s1);  // a mesma: o servidor não duplica a venda
    CHECK(p.respostaCriar(9500, 502, "", "", 0, "", "falha no pix, tente de novo") == NADA);
    CHECK(p.erro() == E_PIX && !strcmp(p.mensagem(), "falha no pix, tente de novo"));
    CHECK(p.tentarDeNovo(10000) == CRIAR && p.sessao() != s1);  // 502: a venda foi cancelada -> sessão nova
    CHECK(p.respostaCriar(10500, 409, "", "", 0, "", "produto 7 indisponivel") == NADA);
    CHECK(p.erro() == E_RECUSADO && !p.podeTentarDeNovo() && !strcmp(p.mensagem(), "produto 7 indisponivel"));
    CHECK(p.tentarDeNovo(11000) == NADA && p.estado() == ERRO);
    CHECK(p.voltar(11000) == NADA && p.estado() == OCIOSO);
    CHECK(p.finalizar(12000) == CRIAR);
    CHECK(p.respostaCriar(12500, 200, "pago", "v1", 500, "", "") == LIMPAR_CARRINHO);  // sessão repetida já paga
  }

  printf("7) Wi-Fi caiu com o QR na tela: 3 consultas sem resposta -> erro; voltar cancela a cobrança\n");
  {
    Pagamento p(aleatorio);
    uint32_t t = aguardando(p);
    const std::string s1 = p.sessao();
    for (int i = 1; i <= 3; i++) {
      t += 3100;  // a próxima consulta vence 3 s depois da resposta (que chega 100 ms depois do pedido)
      CHECK(p.tick(t) == CONSULTAR);
      CHECK(p.respostaConsulta(t + 100, "v1", -1, "") == NADA);
      CHECK(p.estado() == (i < 3 ? AGUARDANDO : ERRO));
    }
    CHECK(p.erro() == E_REDE);
    CHECK(p.tentarDeNovo(t + 1000) == CRIAR && p.sessao() == s1);  // rede voltou: mesma sessão -> mesmo PIX
    CHECK(p.respostaCriar(t + 1500, 200, "aguardando", "v1", 1398, PIX, "") == NADA && p.estado() == AGUARDANDO);
    t += 1500;
    for (int i = 1; i <= 3; i++) {
      t += 3100;
      CHECK(p.tick(t) == CONSULTAR);
      p.respostaConsulta(t + 100, "v1", -1, "");
    }
    CHECK(p.estado() == ERRO);
    CHECK(p.voltar(t + 3000) == CANCELAR && p.estado() == CANCELANDO);  // a cobrança pode estar aguardando
    CHECK(p.respostaCancelar(t + 3100, "v1", -1, "") == NADA && p.estado() == OCIOSO);
    CHECK(p.tomarMotivo() == M_NAO_CANCELOU);
  }

  printf("8) PIX expirou: gerar outro (sessão nova); carrinho mudou com a tela de expirado: volta\n");
  {
    Pagamento p(aleatorio);
    const uint32_t t = aguardando(p);
    const std::string s1 = p.sessao();
    CHECK(p.tick(t + 3000) == CONSULTAR);
    CHECK(p.respostaConsulta(t + 3100, "v1", 200, "expirado") == NADA && p.estado() == EXPIRADO);
    CHECK(p.podeTentarDeNovo());
    CHECK(p.tentarDeNovo(t + 4000) == CRIAR && p.sessao() != s1);
    CHECK(p.respostaCriar(t + 4500, 200, "expirado", "v1", 1398, "", "") == NADA && p.estado() == EXPIRADO);
    CHECK(p.carrinhoMudou(t + 5000) == NADA && p.estado() == OCIOSO && p.tomarMotivo() == M_CARRINHO_MUDOU);
  }

  printf("9) respostas atrasadas e sem resposta nenhuma\n");
  {
    Pagamento p(aleatorio);
    uint32_t t = aguardando(p);
    CHECK(p.respostaConsulta(t + 100, "outra-venda", 200, "pago") == NADA && p.estado() == AGUARDANDO);
    CHECK(p.respostaCancelar(t + 100, "v1", 200, "cancelado") == NADA && p.estado() == AGUARDANDO);  // não pediu
    CHECK(p.respostaCriar(t + 100, 200, "aguardando", "v2", 1, PIX, "") == NADA && !strcmp(p.venda(), "v1"));
    Pagamento q(aleatorio);
    CHECK(q.finalizar(0) == CRIAR);
    CHECK(q.tick(LIMITE_PEDIDO_MS - 1) == NADA && q.estado() == CRIANDO);
    CHECK(q.tick(LIMITE_PEDIDO_MS) == NADA && q.estado() == ERRO && q.erro() == E_REDE);
    CHECK(q.respostaCriar(LIMITE_PEDIDO_MS + 10, 200, "aguardando", "v3", 500, PIX, "") == NADA && q.estado() == ERRO);
    t = 100000;
    CHECK(q.tentarDeNovo(t) == CRIAR);
    CHECK(q.respostaCriar(t + 100, 200, "aguardando", "v3", 500, PIX, "") == NADA);
    CHECK(q.cancelar(t + 200) == CANCELAR);
    CHECK(q.tick(t + 200 + LIMITE_PEDIDO_MS) == NADA && q.estado() == OCIOSO && q.tomarMotivo() == M_NAO_CANCELOU);
  }

  printf("10) consulta que nunca volta (Wi-Fi caiu com ela na fila): conta como falha; o QR não fica parado\n");
  {
    Pagamento p(aleatorio);
    uint32_t t = aguardando(p) + 3000;
    for (int i = 1; i <= FALHAS_CONSULTA; i++) {
      CHECK(p.tick(t) == CONSULTAR);
      t += LIMITE_CONSULTA_MS;
      CHECK(p.tick(t - 1) == NADA);
      p.tick(t);  // venceu: falha
      CHECK(p.estado() == (i < FALHAS_CONSULTA ? AGUARDANDO : ERRO));
    }
    CHECK(p.erro() == E_REDE);
    Pagamento q(aleatorio);
    t = aguardando(q) + 3000;
    CHECK(q.tick(t) == CONSULTAR);
    q.tick(t + LIMITE_CONSULTA_MS);  // 1 falha, e pede de novo na próxima volta
    CHECK(q.tick(t + LIMITE_CONSULTA_MS + 1) == CONSULTAR);
    CHECK(q.respostaConsulta(t + LIMITE_CONSULTA_MS + 50, "v1", 200, "pago") == LIMPAR_CARRINHO);  // a atrasada vale
  }

  printf("\n%s (%d falha(s))\n", falhas ? "REPROVADO" : "OK", falhas);
  return falhas ? 1 : 0;
}
