// Roda o sketch REAL (smartcart.ino + lcd_ui.h) no PC, contra um módulo YRM100 simulado e
// uma "tela" simulada. Dois modos de ligação (ver run_all.sh):
//   USB   : -DRFID_RX_PIN=35 -DRFID_TX_PIN=22  (UART2; Serial Monitor livre)
//   UART0 : padrão do sketch (RX=3, TX=1; o sketch NÃO pode imprimir no Serial)
//   ./sim_test <cenario> [prefixo_snapshot]
#include <tuple>
#include "Arduino.h"
#include "LovyanGFX.hpp"
#include "../../firmware/smartcart/api.h"

// Transporte de rede de mentira (USE_REDE 2, ver rede.h): o cenário vê os pedidos do loop e injeta as respostas.
static std::deque<api::Pedido> simPedidos;
static std::deque<api::Resposta> simRespostas;
static void transporteIniciar() {}
static bool transporteEnviar(const api::Pedido& p) {
  simPedidos.push_back(p);
  return true;
}
static bool transporteReceber(api::Resposta& r) {
  if (simRespostas.empty()) return false;
  r = simRespostas.front();
  simRespostas.pop_front();
  return true;
}
static void simResponder(api::TipoResposta tipo, api::TipoPedido pedido = api::P_CATALOGO, bool ok = false,
                         int status = 0, const char* texto = "", catalogo::Catalogo* cat = nullptr) {
  api::Resposta r;
  r.tipo = tipo;
  r.pedido = pedido;
  r.ok = ok;
  r.status = status;
  r.catalogo = cat;
  snprintf(r.texto, sizeof r.texto, "%s", texto);
  simRespostas.push_back(r);
}
static std::vector<api::Pedido> pedidosDe(api::TipoPedido t) {
  std::vector<api::Pedido> v;
  for (auto& p : simPedidos)
    if (p.tipo == t) v.push_back(p);
  return v;
}

#include "../../firmware/smartcart/smartcart.ino"

static int fails = 0;
static void expect(const char* what, const char* needle, bool want = true) {
  const bool found = g_out.find(needle) != std::string::npos;
  printf("\n  [%s] %s  (%s \"%s\")\n", (found == want) ? "ok" : "FALHOU", what, want ? "contém" : "NÃO contém", needle);
  if (found != want) fails++;
}
static void expectTrue(const char* what, bool cond) {
  printf("\n  [%s] %s\n", cond ? "ok" : "FALHOU", what);
  if (!cond) fails++;
}
// screenHas: o texto apareceu na tela em ALGUM momento.  screenNow: o texto está visível AGORA.
static bool screenHas(const char* text) {
  for (auto& o : lgfx::g_ops)
    if (o.kind == "text" && o.s.find(text) != std::string::npos) return true;
  return false;
}
static bool screenNow(const char* text) {
  for (auto& o : lgfx::g_visible)
    if (o.s.find(text) != std::string::npos) return true;
  return false;
}
// visível agora FORA do cabeçalho (o cabeçalho mostra avisos como "- Tag X removido")
static bool bodyNow(const char* text) {
  for (auto& o : lgfx::g_visible)
    if (o.y >= 44 && o.s.find(text) != std::string::npos) return true;
  return false;
}
// RSSI recebido para um valor de cenário (dado a 15 dBm), com o módulo na potência configurada
static int R(int rssi15) { return rssi15 + SIM_RSSI_OFFSET; }
static std::string fmt(const char* f, ...) {
  char b[160];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}
// toques simulados na tela: (instante, x, y), cada um dura 120 ms
static std::deque<std::tuple<uint32_t, int, int>> touchScript;
static uint32_t touchUpAt = 0;

static std::vector<uint8_t> epcN(uint8_t n) {
  std::vector<uint8_t> e(12, 0);
  e[0] = 0xE2;
  e[11] = n;
  return e;
}

static void runFor(uint32_t ms) {
  const uint32_t end = g_now + ms;
  while (g_now < end) {
    if (!touchScript.empty() && std::get<0>(touchScript.front()) <= g_now) {
      lgfx::g_touchDown = true;
      lgfx::g_touchX = std::get<1>(touchScript.front());
      lgfx::g_touchY = std::get<2>(touchScript.front());
      touchUpAt = g_now + 120;
      touchScript.pop_front();
    }
    if (lgfx::g_touchDown && g_now >= touchUpAt) lgfx::g_touchDown = false;
    loop();
    g_now++;
    sim_tick();
  }
}

static void runUntil(uint32_t t) {
  if (t > g_now) runFor(t - g_now);
}

static const char* snapPrefix = nullptr;
static void snap(const char* name) {
  if (!snapPrefix) return;
  char path[512];
  snprintf(path, sizeof path, "%s_%s.json", snapPrefix, name);
  lgfx::lcdSnapshot(path);
}

int main(int argc, char** argv) {
  const int sc = argc > 1 ? atoi(argv[1]) : 1;
  snapPrefix = argc > 2 ? argv[2] : nullptr;
  sayHook = [](const char* s) {
    g_out += s;
    fputs(s, stdout);
  };
  printf("[modo de ligação: %s]\n", RFID_ON_UART0 ? "UART0 (GPIO3/GPIO1, sem USB)" : "UART2 + USB");

  switch (sc) {
    case 1:  // normal: duas tags entram e saem
      printf("== Cenário 1: ligação ok, 115200 baud, tag forte (-55) e fraca (-75) entram; somem -> saem sozinhas ==\n");
      sim.powerCentiDbm = 2000;  // começa diferente para provar que o sketch ajusta
      sim.field = {{epcN(1), -55, 6000, 9000}, {epcN(2), -75, 7000, 12000}};
      setup();
      runUntil(8500);
      snap("duas_tags");
      expectTrue("tela lista as tags 1 e 2 (sem cadastro)", screenNow("Tag 000001") && screenNow("Tag 000002"));
      expectTrue("tela mostra '2 itens'", screenNow("2 itens"));
      expectTrue("tela mostra preço não cadastrado", screenNow("R$ --"));
      runUntil(18500);  // t=18,5 s: tag 1 sumiu em 9 s -> sai em 9+7 s; tag 2 sumiu em 12 s -> sai em 19 s
      snap("fim");
      expect("módulo detectado", "Módulo respondeu a 115200");
      expect("versão lida", "M100 26dBm V1.0");
      expect("sleep desligado", "sleep automático desligado: ok");
      { char m[40]; snprintf(m, sizeof m, "potência %d dBm: ok", RFID_POWER_DBM); expect("potência ajustada", m); }
      expect("começou no modo contínuo", "modo contínuo (multi-poll) ligado");
      expectTrue("módulo simulado ficou em multi-poll", sim.multi);
      expect("tag 1 (-55 dBm) adicionada", "[+] Tag 000001  R$ --");
      expect("tag 2 (-75 dBm: sem filtro de sinal) adicionada", "[+] Tag 000002  R$ --");
      expectTrue("módulo ficou com a potência configurada", sim.powerCentiDbm == RFID_POWER_DBM * 100);
      expectTrue("região US (2) configurada", sim.region == 2);
      expectTrue("sleep do módulo = 0", sim.idleMinutes == 0);
      expectTrue("tag 1 adicionada UMA vez só (3 s lida sem parar)",
                 g_out.find("[+] Tag 000001") == g_out.rfind("[+] Tag 000001"));
      expect("tag 1 saiu sozinha (7 s sem leitura)", "[auto] Tag 000001 saiu do carrinho (7 s sem leitura)");
      expect("tag 2 ainda não (só 6,5 s sem leitura)", "[auto] Tag 000002", false);
      expectTrue("tela volta a '1 item' com a tag 2", bodyNow("1 item") && bodyNow("Tag 000002") && !bodyNow("Tag 000001"));
      {
        // Eco para o PC: no modo UART0 sai na linha do módulo; no UART2 sai no USB (g_out).
        const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
        { char r[40]; snprintf(r, sizeof r, "#READY,115200,%d\n", RFID_POWER_DBM);
          expectTrue("eco #READY", ch.find(r) != std::string::npos); }
        expectTrue("eco #R (cada leitura)", ch.find(fmt("#R,E20000000000000000000001,%d\n", R(-55))) != std::string::npos);
        expectTrue("eco #TAG+ da tag 1", ch.find(fmt("#TAG+,E20000000000000000000001,%d\n", R(-55))) != std::string::npos);
        expectTrue("eco #TAG+ da tag 2", ch.find(fmt("#TAG+,E20000000000000000000002,%d\n", R(-75))) != std::string::npos);
        expectTrue("eco #TAG- da tag 1", ch.find("#TAG-,E20000000000000000000001,") != std::string::npos);
        expectTrue("eco #ADD da tag 1", ch.find(fmt("#ADD,E20000000000000000000001,%d,1\n", R(-55))) != std::string::npos);
        expectTrue("eco #ADD da tag 2", ch.find(fmt("#ADD,E20000000000000000000002,%d,1\n", R(-75))) != std::string::npos);
        expectTrue("eco #AUTO da tag 1", ch.find("#AUTO,E20000000000000000000001,7000,0\n") != std::string::npos);
        expectTrue("eco #CFG", ch.find(fmt("#CFG,1,%d\n", CART_AUSENCIA_MS)) != std::string::npos);
        expectTrue("log de depuração #LOG,RFID", ch.find(fmt("#LOG,RFID,configurado: baud 115200, regiao 2, potencia %d dBm\n",
                                                             RFID_POWER_DBM)) != std::string::npos);
        expectTrue("módulo simulado não viu nenhum frame inválido por causa do eco",
                   sim.rxParser.badChecksum == 0 && sim.rxParser.badFraming == 0);
      }
      break;

    case 2:  // módulo falando a 9600
      printf("== Cenário 2: módulo a 9600 baud (auto-detecção) ==\n");
      sim.baud = 9600;
      sim.field = {{epcN(7), -48, 5000, 8000}};
      setup();
      runFor(10000);
      expect("tentou outro baud", "tentando 9600 baud");
      expect("achou a 9600", "Módulo respondeu a 9600 baud");
      expect("adicionou a tag", "[+] Tag 000007");
      break;

    case 3:  // módulo sem energia / fios soltos
      printf("== Cenário 3: módulo sem energia ==\n");
      sim.neverPowered = true;
      setup();
      runFor(6000);
      snap("sem_modulo");
      expect("diagnóstico", "O módulo NÃO respondeu");
      expect("causa: nenhum byte", "Nenhum byte chegou no RX");
      expect("dica de fiação", "TXD do módulo -> GPIO");
      expect("não finge que está pronto", "Pronto!", false);
      expectTrue("tela avisa 'MODULO NAO RESPONDE'", screenHas("MODULO NAO RESPONDE"));
      expectTrue("tela mostra a dica de diagnóstico", screenHas("Nenhum byte no RX"));
      break;

    case 4:  // lixo na linha
      printf("== Cenário 4: lixo na linha ==\n");
      sim.garbage = true;
      sim.baud = 4800;  // host nunca acerta, mas a linha continua cheia de lixo
      setup();
      runFor(2000);
      expect("diagnóstico de lixo", "Chegaram bytes, mas nenhum frame válido");
      break;

    case 5:  // módulo liga depois (retry automático)
      printf("== Cenário 5: módulo só é energizado em t=12 s (retry automático) ==\n");
      sim.poweredAt = 12000;
      sim.field = {{epcN(9), -50, 20000, 26000}};
      setup();
      runFor(30000);
      expect("primeiro falha", "O módulo NÃO respondeu");
      expect("depois conecta sozinho", "Módulo respondeu a 115200");
      expect("e adiciona a tag", "[+] Tag 000009");
      break;

    case 6:  // comandos pelo Serial Monitor (só no modo UART2)
#if RFID_ON_UART0
      printf("== Cenário 6: não se aplica no modo UART0 (sem Serial Monitor) ==\n");
#else
      printf("== Cenário 6: comandos do Serial Monitor ==\n");
      startInMulti = false;  // o roteiro abaixo começa no modo simples (p26 exige modo simples)
      sim.field = {{epcN(3), -58, 3000, 30000}};
      sim.usbScript = {{6000, "p26"}, {6500, "m"}, {9000, "l"}, {9500, "s"}, {10000, "m"},
                       {11000, "i"}, {11500, "d"}, {12000, "h"}, {12500, "xyz"}, {13000, "p99"}};
      setup();
      runFor(15000);
      expect("potência 26", "potência 26 dBm: ok");
      expectTrue("módulo ficou com 26 dBm", sim.powerCentiDbm == 2600);
      expect("multi-poll ligou", "modo contínuo (multi-poll) ligado");
      expect("lista de tags", "--- 1 tag(s) presente(s) ---");
      expect("estatísticas", "--- estatísticas ---");
      expect("voltou ao simples", "modo simples ligado");
      expectTrue("multi-poll desligado no módulo", !sim.multi);
      expect("info", "Fabricante : MagicRF");
      expect("dump", "dump hex: ligado");
      expect("ajuda", "Comandos: h ajuda");
      expect("comando inválido", "comando desconhecido: 'xyz'");
      expect("potência inválida", "Use p15 .. p26");
#endif
      break;

    case 7: {  // carrinho: leitura única adiciona; leitura intermitente não remove; ausência remove
      printf("== Cenário 7: adicionar com 1 leitura, lacunas < %d ms, remoção automática ==\n", CART_AUSENCIA_MS);
      // A = aparece por um instante (1 inventário), volta 4 s depois (não duplica), some -> sai em +7 s,
      //     depois aparece de novo por um instante -> volta ao carrinho
      // B = leitura intermitente com buracos de 4-5 s: nunca sai
      // C = parado no cesto, lido sem parar
      sim.field = {
          {epcN(0xA), -70, 5000, 5040},  {epcN(0xA), -70, 9000, 9500},  {epcN(0xA), -70, 19000, 19040},
          {epcN(0xB), -74, 6000, 8000},  {epcN(0xB), -74, 12000, 14000}, {epcN(0xB), -74, 19000, 60000},
          {epcN(0xC), -60, 7000, 60000},
      };
      setup();
      runUntil(10000);
      snap("carrinho_3_itens");
      expect("A adicionado com uma leitura só", "[+] Tag 00000A");
      expect("B adicionado", "[+] Tag 00000B");
      expect("C adicionado", "[+] Tag 00000C");
      expectTrue("tela mostra '3 itens'", bodyNow("3 itens"));
      expectTrue("A visto de novo em 9 s NÃO duplica", g_out.find("[+] Tag 00000A") == g_out.rfind("[+] Tag 00000A"));
      runUntil(16000);  // A: última leitura ~9,5 s -> sai em ~16,5 s
      expect("A ainda no carrinho em 16 s", "[auto] Tag 00000A", false);
      runUntil(17000);
      expect("A saiu sozinho", "[auto] Tag 00000A saiu do carrinho (7 s sem leitura)");
      expectTrue("tela mostra '2 itens'", bodyNow("2 itens") && !bodyNow("Tag 00000A"));
      runUntil(20000);
      expectTrue("A voltou com uma leitura só", g_out.find("[+] Tag 00000A") != g_out.rfind("[+] Tag 00000A"));
      expectTrue("tela mostra '3 itens'", bodyNow("3 itens"));
      runUntil(30000);
      expect("B (buracos de 4-5 s) nunca saiu", "[auto] Tag 00000B", false);
      expect("C nunca saiu", "[auto] Tag 00000C", false);
      expectTrue("B adicionado uma vez só", g_out.find("[+] Tag 00000B") == g_out.rfind("[+] Tag 00000B"));
      snap("fim");
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("eco #AUTO de A", ch.find("#AUTO,E2000000000000000000000A,") != std::string::npos);
      break;
    }

    case 8: {  // interface de toque completa
      printf("== Cenário 8: interface de toque (+/-, remover com 'Sim', detalhe, finalizar, pagar) ==\n");
      // As duas tags ficam no cesto (lidas sem parar) o tempo todo.
      sim.field = {{epcN(1), -60, 5000, 60000}, {epcN(2), -62, 6000, 60000}};
      // 1ª linha da lista (y 44..93) = a mais recente (tag 2). Com preços "R$ --" (70 px no shim): [-] x 266..310, [+] x 346..390.
      touchScript = {
          {10000, 368, 68},   // [+] na tag 2 -> qtd 2
          {11000, 288, 68},   // [-] -> qtd 1
          {12000, 288, 68},   // [-] com qtd 1 -> "Remover do carrinho?"
          {13000, 100, 280},  // [Cancelar]
          {14000, 288, 68},   // [-] de novo
          {15000, 350, 280},  // [Sim] -> remove (a tag 2 continua no cesto e não pode voltar)
          {18000, 100, 68},   // toca no nome (agora a 1ª linha é a tag 1) -> detalhe
          {19000, 90, 280},   // [< Voltar]
          {20000, 400, 280},  // [Finalizar]
          {21000, 320, 280},  // [Simular pagamento]
          {27000, 440, 20},   // toca no status do topo -> diagnóstico
          {28000, 100, 20},   // toca no topo do diagnóstico -> volta
      };
      setup();
      runUntil(9000);
      snap("lista");
      expectTrue("lista com 2 itens", bodyNow("2 itens") && bodyNow("Tag 000001") && bodyNow("Tag 000002"));
      expectTrue("botão Finalizar e sem o antigo 'Remover'", bodyNow("Finalizar") && !bodyNow("Remover"));
      runUntil(10500);
      snap("qtd_2");
      expect("+ aumentou a quantidade", "Tag 000002: qtd 2");
      expectTrue("rodapé conta 3 itens", bodyNow("3 itens"));
      runUntil(11500);
      expect("- diminuiu a quantidade", "Tag 000002: qtd 1");
      runUntil(12500);
      snap("confirma");
      expectTrue("- com qtd 1 pergunta", bodyNow("Remover do carrinho?") && bodyNow("Tag 000002") && bodyNow("Sim"));
      expect("ainda não removeu", "[-] Tag 000002 removido", false);
      runUntil(13500);
      expectTrue("Cancelar volta à lista com 2 itens", bodyNow("2 itens") && bodyNow("Tag 000002"));
      runUntil(15500);
      expect("Sim removeu", "[-] Tag 000002 removido");
      expectTrue("lista com 1 item", bodyNow("1 item") && !bodyNow("Tag 000002"));
      runUntil(17500);
      expectTrue("tag 2 continua sendo lida mas NÃO volta",
                 g_out.find("[+] Tag 000002") == g_out.rfind("[+] Tag 000002") && bodyNow("1 item"));
      runUntil(18500);
      snap("detalhe");
      expectTrue("detalhe da tag 1", bodyNow("Tag 000001") && bodyNow("Quantidade: 1") && bodyNow("Remover item"));
      runUntil(19500);
      expectTrue("voltou à lista", bodyNow("1 item") && bodyNow("Finalizar"));
      runUntil(20500);
      snap("finalizar");
      expectTrue("tela finalizar", bodyNow("Sua compra") && bodyNow("Simular pagamento"));
      runUntil(21500);
      snap("obrigado");
      expectTrue("pagamento aprovado", bodyNow("Pagamento aprovado!"));
      runUntil(26500);
      expectTrue("depois do pagamento: carrinho vazio (as tags pagas continuam no cesto e não voltam)",
                 bodyNow("Carrinho vazio"));
      runUntil(27500);
      snap("diagnostico");
      expectTrue("diagnóstico aberto", screenNow("< Voltar"));
      runUntil(28500);
      expectTrue("voltou do diagnóstico", bodyNow("Carrinho vazio") && !screenNow("< Voltar"));
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("eco #QTD", ch.find("#QTD,E20000000000000000000002,2\n") != std::string::npos);
      expectTrue("eco #DEL", ch.find("#DEL,E20000000000000000000002\n") != std::string::npos);
      expectTrue("eco #PAGO", ch.find("#PAGO,1,") != std::string::npos);
      expectTrue("eco #T (toque)", ch.find("#T,368,68\n") != std::string::npos);
      break;
    }

    case 9: {  // catálogo da flash (LittleFS) + troca de catálogo com o carrinho cheio
      printf("== Cenário 9: /catalogo.json na flash; tags 1 e 4 = mesmo produto; troca de catálogo ==\n");
      simfs::arquivos()["/catalogo.json"] =
          "{\"versao\": 21, \"produtos\": [{\"id\": 42, \"nome\": \"Feijão Carioca 1kg\", \"preco\": 849},\n"
          "  {\"id\": 43, \"nome\": \"Arroz Branco 5kg\", \"preco\": 2790}],\n"
          " \"tags\": [{\"epc\": \"E20000000000000000000001\", \"produto\": 42},\n"
          "  {\"epc\": \"E20000000000000000000004\", \"produto\": 42}, {\"epc\": \"E20000000000000000000003\", \"produto\": 43}]}";
      sim.field = {{epcN(1), -60, 5000, 60000}, {epcN(4), -62, 6000, 60000}, {epcN(3), -64, 7000, 60000}};
      setup();
      expect("catálogo veio da flash", "Catalogo (flash): versao 21, 2 produtos, 3 tags\n");
      runUntil(9000);
      snap("catalogo_flash");
      expect("feijão adicionado com nome sem acento e preço", "[+] Feijao Carioca 1kg  R$ 8,49");
      expect("2ª tag do feijão agrupa na mesma linha", "[+] Feijao Carioca 1kg  qtd 2");
      expect("arroz adicionado", "[+] Arroz Branco 5kg  R$ 27,90");
      expectTrue("tela: 2 linhas, 3 itens, total R$ 44,88",
                 bodyNow("Feijao Carioc") && bodyNow("Arroz Branco") && bodyNow("3 itens") && bodyNow("R$ 44,88"));
      {
        const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
        expectTrue("eco #ADD com qtd 2", ch.find(fmt("#ADD,E20000000000000000000004,%d,2\n", R(-62))) != std::string::npos);
        expectTrue("log #LOG,CATALOGO da flash", ch.find("#LOG,CATALOGO,flash: versao 21, 2 produtos, 3 tags,") != std::string::npos);
      }
      // catálogo novo (como a fase 5 fará depois de baixar): feijão mais caro, arroz desativado
      expectTrue("catálogo novo carregado",
                 catalogoAtivo.carregarTexto("{\"versao\":22,\"produtos\":[{\"id\":42,\"nome\":\"Feijao Carioca 1kg\",\"preco\":999}],"
                                             "\"tags\":[{\"epc\":\"E20000000000000000000001\",\"produto\":42},"
                                             "{\"epc\":\"E20000000000000000000004\",\"produto\":42}]}"));
      aoTrocarCatalogo();
      runUntil(10000);
      snap("catalogo_trocado");
      expectTrue("tela: preço novo do feijão (total R$ 19,98) e arroz 'Indisponivel'",
                 bodyNow("Feijao Carioc") && bodyNow("Indisponivel") && bodyNow("R$ 19,98") && !bodyNow("Arroz"));
      expectTrue("o carrinho não perdeu itens com a troca", bodyNow("3 itens"));
      break;
    }

    case 10: {  // catálogo da flash estragado -> catálogo de reserva (produtos.h)
      printf("== Cenário 10: /catalogo.json cortado -> catálogo de reserva com as tags reais ==\n");
      simfs::arquivos()["/catalogo.json"] = "{\"versao\": 30, \"produtos\": [{\"id\": 1, \"nome\": \"Lei";
      std::vector<uint8_t> leite(12);
      catalogo::epcDoTexto("E2004717D9706426E17E010C", leite.data());
      sim.field = {{leite, -60, 5000, 60000}, {epcN(2), -62, 6000, 60000}};
      setup();
      expect("usou a reserva e disse por quê", "Catalogo (reserva): versao ");
      expect("motivo: json cortado", " - json cortado\n");
      runUntil(8000);
      snap("catalogo_reserva");
      expect("tag real com nome e preço da reserva", "[+] Leite Integral 1L  R$ 5,49");
      expect("tag fora do catálogo continua 'Tag ...'", "[+] Tag 000002  R$ --");
      expectTrue("tela mostra o leite", bodyNow("Leite Integral") && bodyNow("2 itens"));
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("log #LOG,CATALOGO da reserva", ch.find("#LOG,CATALOGO,reserva: versao ") != std::string::npos &&
                                                     ch.find(" - json cortado\n") != std::string::npos);
      break;
    }

    case 11: {  // rede (fase 5): catálogo e status periódicos, tag sem cadastro, troca de catálogo, Wi-Fi caindo
      printf("== Cenário 11: rede (períodos de %d s no teste): catálogo, status, Wi-Fi ==\n", REDE_STATUS_MS / 1000);
      std::vector<uint8_t> leite(12);
      catalogo::epcDoTexto("E2004717D9706426E17E010C", leite.data());
      sim.field = {{epcN(1), -60, 3000, 120000}, {leite, -58, 4000, 120000}, {epcN(2), -62, 34000, 120000}};
      setup();
      const uint32_t versaoReserva = catalogoAtivo.versao();
      const uint32_t t0 = g_now;  // o setup() já gastou tempo (detecção do módulo); os pedidos contam daqui
      printf("  fim do setup em %u ms\n", (unsigned)t0);
      runFor(10);
      {
        auto cats = pedidosDe(api::P_CATALOGO);
        auto sts = pedidosDe(api::P_STATUS);
        expectTrue("ao ligar: pede o catálogo com a versão que tem", cats.size() == 1 && cats[0].versao == versaoReserva);
        expectTrue("ao ligar: manda o status (bateria null, fw, sem tags)",
                   sts.size() == 1 && std::string(sts[0].corpo) ==
                                          "{\"bateria\":null,\"fw\":\"" FW_VERSAO "\",\"tags_desconhecidas\":[]}");
      }
      runUntil(t0 + 1000);
      expectTrue("antes de conectar: ícone de Wi-Fi 'sem rede'", cartView.wifi == 0);
      simResponder(api::R_WIFI, api::P_CATALOGO, true, 0, "ip 10.0.0.2");
      simResponder(api::R_CATALOGO_IGUAL);
      simResponder(api::R_STATUS_OK, api::P_STATUS);
      runUntil(t0 + 8000);
      snap("rede_conectada");
      expect("avisa que conectou", "Wi-Fi conectado\n");
      expectTrue("ícone de Wi-Fi 'conectado'", cartView.wifi == 1);
      expectTrue("leite (reserva) e tag sem cadastro no carrinho", bodyNow("Leite Integral") && bodyNow("Tag 000001"));
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("log da tag sem cadastro",
                 ch.find("#LOG,REDE,tag sem cadastro: E20000000000000000000001 (1 na lista)\n") != std::string::npos);
      expectTrue("o leite (cadastrado) não entra na lista", ch.find("tag sem cadastro: E2004717D9706426E17E010C") == std::string::npos);
      runUntil(t0 + 19900);
      expectTrue("nada de pedido novo antes do período", simPedidos.size() == 2);
      runUntil(t0 + 20100);
      {
        auto sts = pedidosDe(api::P_STATUS);
        expectTrue("status do período leva a tag sem cadastro",
                   sts.size() == 2 && std::string(sts[1].corpo).find("\"E20000000000000000000001\"") != std::string::npos);
        expectTrue("catálogo pedido de novo no período", pedidosDe(api::P_CATALOGO).size() == 2);
      }
      // a API mudou: leite mais caro e a tag 1 agora é um produto novo
      auto* novo = new catalogo::Catalogo;
      novo->carregarTexto("{\"versao\":99,\"produtos\":[{\"id\":1,\"nome\":\"Leite Integral 1L\",\"preco\":600},"
                          "{\"id\":50,\"nome\":\"P\xC3\xA3o de Queijo\",\"preco\":990}],"
                          "\"tags\":[{\"epc\":\"E2004717D9706426E17E010C\",\"produto\":1},"
                          "{\"epc\":\"E20000000000000000000002\",\"produto\":50}]}");
      simResponder(api::R_CATALOGO_NOVO, api::P_CATALOGO, false, 200, "", novo);
      simResponder(api::R_FALHA, api::P_STATUS, false, 500, "erro interno");
      runUntil(t0 + 21000);
      snap("catalogo_da_rede");
      expect("troca de catálogo avisada", "Catalogo atualizado: versao 99, 2 produtos\n");
      expectTrue("log do catálogo novo (origem rede)", ch.find("#LOG,CATALOGO,rede: versao 99, 2 produtos, 2 tags,") != std::string::npos);
      expectTrue("leite com o preço novo na tela", bodyNow("Leite Integral") && bodyNow("R$ 6,00"));
      expectTrue("log da falha do status", ch.find("#LOG,REDE,status falhou (500): erro interno\n") != std::string::npos);
      {
        char r[80];
        redeResumo(r, sizeof r);
        expectTrue("diagnóstico mostra a falha até dar certo de novo",
                   std::string(r).find("| erro status 500 erro interno") != std::string::npos);
      }
      runUntil(t0 + 26200);  // falhou em t0 + ~20,1 s -> tenta de novo em REDE_REPETIR_MS (5 s no teste)
      {
        auto sts = pedidosDe(api::P_STATUS);
        expectTrue("status repetido depois da falha, ainda com a tag",
                   sts.size() == 3 && std::string(sts[2].corpo).find("\"E20000000000000000000001\"") != std::string::npos);
      }
      simResponder(api::R_STATUS_OK, api::P_STATUS);
      simResponder(api::R_WIFI, api::P_CATALOGO, false, 0, "(status 5)");
      runUntil(t0 + 36000);
      snap("sem_wifi");
      expect("avisa que o Wi-Fi caiu", "Wi-Fi caiu\n");
      expectTrue("ícone de Wi-Fi 'sem rede'", cartView.wifi == 0);
      expect("sem Wi-Fi, o carrinho continua lendo (RNF08): produto novo do catálogo entra", "[+] Pao de Queijo  R$ 9,90");
      {
        char r[80];
        redeResumo(r, sizeof r);
        printf("\n  diagnóstico: \"%s\"\n", r);
        expectTrue("linha de rede do diagnóstico", std::string(r).find("WiFi sem rede | catalogo v99 (rede) | sinc ha") == 0);
      }
      runUntil(t0 + 46500);
      {
        auto cats = pedidosDe(api::P_CATALOGO);
        auto sts = pedidosDe(api::P_STATUS);
        expectTrue("próximo pedido de catálogo já com a versão 99", cats.size() == 3 && cats[2].versao == 99);
        // status confirmado: a lista esvazia; a tag 1 continua no cesto e sem cadastro, então volta na leitura
        // seguinte e vai de novo (o banco atualiza o "visto_em"). A tag 2 virou produto: não vai.
        const std::string c4 = sts.size() == 4 ? sts[3].corpo : "";
        expectTrue("próximo status: a tag 1 de novo (uma vez), a tag 2 (cadastrada agora) não",
                   c4.find("[\"E20000000000000000000001\"]") != std::string::npos);
        size_t vezes = 0;
        for (size_t i = ch.find("tag sem cadastro: E20000000000000000000001 (1 na lista)"); i != std::string::npos;
             i = ch.find("tag sem cadastro: E20000000000000000000001 (1 na lista)", i + 1))
          vezes++;
        expectTrue("a lista foi esvaziada depois da confirmação (a tag 1 entrou de novo)", vezes == 2);
      }
      break;
    }
  }

  // Verificações gerais (todos os cenários)
  expectTrue("nenhum texto passou da borda da tela (estimativa)", lgfx::g_overflow == 0);
  if (lgfx::g_overflow) printf("     1º texto fora da tela: \"%s\"\n", lgfx::g_overflowText.c_str());
#if RFID_ON_UART0
  expectTrue("modo UART0: o sketch NUNCA imprimiu no Serial (senão corromperia o módulo)", g_serialPrints == 0);
#endif
  printf("\n\n>>> cenário %d: %s (%d falha(s))\n", sc, fails ? "REPROVADO" : "OK", fails);
  return fails ? 1 : 0;
}
