// Teste de PC (sem hardware) da parte da rede que não depende de Wi-Fi (firmware/smartcart/api.h).
// Compilar e rodar:
//   g++ -std=c++17 -Wall -Wextra -I../firmware/smartcart api_test.cpp -o api_test && ./api_test
//   (Windows sem g++: python -m ziglang c++ ... no lugar de g++)
#include <cstdio>
#include <string>

#include "api.h"

static int falhas = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    if (!(cond)) {                                          \
      printf("  FALHOU: %s (linha %d)\n", #cond, __LINE__); \
      falhas++;                                             \
    }                                                       \
  } while (0)

static std::string epc(int n) {
  char b[32];
  snprintf(b, sizeof b, "E2004717D9706426E17E%04X", n);
  return b;
}

int main() {
  printf("1) agenda: pede ao ligar, um pedido por vez, a cada período; falha tenta antes\n");
  {
    api::Periodico a(300000, 30000);
    CHECK(a.devePedir(0));  // ao ligar
    a.pediu(0);
    CHECK(!a.devePedir(1000));      // pendente
    CHECK(!a.devePedir(400000));    // pendente mesmo depois do período (sem rede: espera na fila)
    a.respondeu();
    CHECK(!a.devePedir(299999));
    CHECK(a.devePedir(300000));
    a.pediu(300000);
    a.falhou(301000);               // falhou: tenta em 30 s, não em 5 min
    CHECK(!a.devePedir(330999));
    CHECK(a.devePedir(331000));
    a.pediu(331000);
    a.respondeu();
    CHECK(!a.devePedir(331000 + 299999) && a.devePedir(331000 + 300000));  // de volta ao período normal
    a.falhou(331000 + 1000);        // falha sem pedido pendente não atrasa: só adianta se for mais cedo
    CHECK(a.devePedir(331000 + 31000));
  }
  {
    api::Periodico a(300000, 30000);  // millis() dando a volta (49,7 dias)
    const uint32_t t = 0xFFFFF000u;
    a.agoraMesmo(t);
    CHECK(a.devePedir(t));
    a.pediu(t);
    a.respondeu();
    CHECK(!a.devePedir(t + 299999u));  // t + 299999 já deu a volta
    CHECK(a.devePedir(t + 300000u));
  }

  printf("2) EPCs sem produto: sem repetir, no máximo 20, confirmação só dos enviados\n");
  {
    api::EpcsDesconhecidos d;
    CHECK(d.adicionar(epc(1).c_str()));
    CHECK(!d.adicionar(epc(1).c_str()));  // repetido
    CHECK(!d.adicionar("E200"));            // curto
    for (int i = 2; i <= 25; i++) d.adicionar(epc(i).c_str());
    CHECK(d.n() == api::MAX_DESCONHECIDOS);
    CHECK(d.epc(19) == epc(20));
    d.confirmarEnvio(20);
    CHECK(d.n() == 0);
    d.adicionar(epc(30).c_str());
    d.adicionar(epc(31).c_str());
    d.adicionar(epc(32).c_str());
    d.confirmarEnvio(2);  // os 2 primeiros foram; o 3º chegou depois do envio e fica
    CHECK(d.n() == 1 && d.epc(0) == epc(32));
    d.confirmarEnvio(5);  // mais do que tem: não quebra
    CHECK(d.n() == 0);
  }

  printf("3) corpo do POST /status\n");
  {
    api::EpcsDesconhecidos d;
    char b[api::CORPO_MAX];
    int env = -1;
    CHECK(api::corpoStatus(b, sizeof b, -1, "0.5.0", d, env) > 0);
    CHECK(std::string(b) == "{\"bateria\":null,\"fw\":\"0.5.0\",\"tags_desconhecidas\":[]}" && env == 0);
    d.adicionar(epc(1).c_str());
    d.adicionar(epc(2).c_str());
    CHECK(api::corpoStatus(b, sizeof b, 82, "0.5.0", d, env) > 0);
    CHECK(std::string(b) == "{\"bateria\":82,\"fw\":\"0.5.0\",\"tags_desconhecidas\":[\"" + epc(1) + "\",\"" + epc(2) + "\"]}");
    CHECK(env == 2);
    for (int i = 3; i <= 20; i++) d.adicionar(epc(i).c_str());
    const size_t n = api::corpoStatus(b, sizeof b, 100, "0.5.0", d, env);
    CHECK(n > 0 && n < sizeof b && env == 20 && b[n - 1] == '}');
    printf("   status com 20 EPCs: %u bytes (cabe em %u)\n", (unsigned)n, (unsigned)sizeof b);
    char pequeno[120];
    const size_t m = api::corpoStatus(pequeno, sizeof pequeno, -1, "0.5.0", d, env);  // não cabe tudo: vai o que cabe
    CHECK(m > 0 && env >= 1 && env < 20 && std::string(pequeno).substr(m - 2) == "]}");
  }

  printf("4) mensagem de erro da API\n");
  {
    char e[64];
    api::erroDaResposta("{\"erro\": \"token invalido\"}", e, sizeof e);
    CHECK(std::string(e) == "token invalido");
    api::erroDaResposta("{\"erro\":\"valor minimo do pix: R$ 5,00\",\"minimo\":500}", e, sizeof e);
    CHECK(std::string(e) == "valor minimo do pix: R$ 5,00");
    api::erroDaResposta("<html>\nBad Gateway</html>", e, sizeof e);
    CHECK(std::string(e) == "<html> Bad Gateway</html>");
    api::erroDaResposta(nullptr, e, sizeof e);
    CHECK(e[0] == '\0');
    char curto[6];
    api::erroDaResposta("{\"erro\": \"token invalido\"}", curto, sizeof curto);
    CHECK(std::string(curto) == "token");
  }

  printf("5) espera da reconexão do Wi-Fi: 1, 2, 4... até 60 s\n");
  {
    CHECK(api::esperaReconexaoMs(0) == 1000 && api::esperaReconexaoMs(1) == 2000 && api::esperaReconexaoMs(2) == 4000);
    CHECK(api::esperaReconexaoMs(5) == 32000 && api::esperaReconexaoMs(6) == 60000 && api::esperaReconexaoMs(100) == 60000);
  }

  printf("6) cobrança: corpo do POST /cobranca e leitura das respostas\n");
  {
    char b[api::CORPO_MAX];
    const api::ItemCobranca itens[] = {{7, 2}, {1, 1}};
    CHECK(api::corpoCobranca(b, sizeof b, "9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f", itens, 2) > 0);
    CHECK(std::string(b) ==
          "{\"sessao\":\"9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f\",\"itens\":[{\"produto\":7,\"qtd\":2},{\"produto\":1,\"qtd\":1}]}");
    api::ItemCobranca muitos[api::MAX_ITENS_COBRANCA];
    for (int i = 0; i < api::MAX_ITENS_COBRANCA; i++) muitos[i] = {100000 + i, 99};
    const size_t n = api::corpoCobranca(b, sizeof b, "9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f", muitos, api::MAX_ITENS_COBRANCA);
    CHECK(n > 0);
    printf("   cobrança com 48 produtos: %u bytes (cabe em %u)\n", (unsigned)n, (unsigned)sizeof b);
    char pequeno[60];
    CHECK(api::corpoCobranca(pequeno, sizeof pequeno, "9d3c1f0e-1b2a-4c3d-8e9f-0a1b2c3d4e5f", itens, 2) == 0);

    api::Resposta r;
    api::lerCobranca("{\"venda_id\": \"e3c71581-e01d-4ac8-b3a9-9e13e88ca5dd\", \"valor\": 500, \"status\": \"aguardando\",\n"
                     " \"pix_payload\": \"00020101021226820014br.gov.bcb.pix2560pix.asaas.com/qr/cobv/x6304ABCD\",\n"
                     " \"expira_em\": \"2026-12-04T01:23:08.551+00:00\"}",
                     r);
    CHECK(std::string(r.venda) == "e3c71581-e01d-4ac8-b3a9-9e13e88ca5dd" && r.valor == 500);
    CHECK(std::string(r.situacao) == "aguardando" && r.texto[0] == '\0');
    CHECK(std::string(r.pix) == "00020101021226820014br.gov.bcb.pix2560pix.asaas.com/qr/cobv/x6304ABCD");
    api::Resposta r2;
    api::lerCobranca("{\"erro\":\"venda ja paga\",\"status\":\"pago\"}", r2);
    CHECK(std::string(r2.texto) == "venda ja paga" && std::string(r2.situacao) == "pago" && r2.venda[0] == '\0');
    api::Resposta r3;
    api::lerCobranca("{\"erro\": \"valor minimo do pix: R$ 5,00\", \"minimo\": 500}", r3);
    CHECK(std::string(r3.texto) == "valor minimo do pix: R$ 5,00" && r3.situacao[0] == '\0' && r3.valor == 0);
    api::Resposta r4;
    api::lerCobranca("{\"x\": \"status\", \"status\":\"expirado\"}", r4);  // "status" como valor não confunde
    CHECK(std::string(r4.situacao) == "expirado");
    api::Resposta r5;
    api::lerCobranca("<html>502 Bad Gateway</html>", r5);  // não é JSON: tudo vazio
    CHECK(r5.situacao[0] == '\0' && r5.texto[0] == '\0');
  }

  printf("\n%s (%d falha(s))\n", falhas ? "REPROVADO" : "OK", falhas);
  return falhas ? 1 : 0;
}
