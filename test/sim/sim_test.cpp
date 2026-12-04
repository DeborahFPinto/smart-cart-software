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
// Resposta de um pedido de cobrança (como a tarefa de rede devolve: status < 0 = sem resposta).
static void simCobranca(api::TipoPedido pedido, int status, const char* situacao, const char* venda = "",
                        int32_t valor = 0, const char* pix = "", const char* erro = "") {
  api::Resposta r;
  r.tipo = api::R_COBRANCA;
  r.pedido = pedido;
  r.ok = status >= 200 && status < 300;
  r.status = status;
  snprintf(r.situacao, sizeof r.situacao, "%s", situacao);
  snprintf(r.venda, sizeof r.venda, "%s", venda);
  r.valor = valor;
  snprintf(r.pix, sizeof r.pix, "%s", pix);
  snprintf(r.texto, sizeof r.texto, "%s", erro);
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
static std::vector<uint8_t> epcHex(const char* hex) {
  std::vector<uint8_t> e(12);
  catalogo::epcDoTexto(hex, e.data());
  return e;
}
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
      modoDemo = true;  // MODO_DEMO 1: "Simular pagamento" (o PIX de verdade está nos cenários 12 a 14)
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

    case 12: {  // pagamento PIX (fase 7): caminho feliz
      printf("== Cenário 12: Finalizar -> Pagar com PIX -> QR -> consulta a cada 3 s -> pago -> carrinho vazio ==\n");
      const std::vector<uint8_t> leite1 = epcHex("E2004717D9706426E17E010C"), leite2 = epcHex("E2004717D9B06426E1820113"),
                                 cafe = epcHex("E2004717DA306426E18A010B");
      sim.field = {{leite1, -58, 3000, 120000}, {leite2, -60, 3500, 120000}, {cafe, -61, 4000, 120000}};
      setup();
      const uint32_t t0 = g_now;
      simResponder(api::R_WIFI, api::P_CATALOGO, true, 0, "ip 10.0.0.2");
      touchScript = {{t0 + 8000, 400, 280}, {t0 + 9000, 320, 280}};  // [Finalizar], [Pagar com PIX]
      runUntil(t0 + 8500);
      snap("pix_finalizar");
      expectTrue("finalizar: total R$ 29,88 e botão Pagar com PIX (sem QR de demonstração)",
                 bodyNow("R$ 29,88") && bodyNow("Pagar com PIX") && !bodyNow("Simular pagamento") &&
                     !bodyNow("QR de demonstracao"));
      runUntil(t0 + 9300);
      snap("pix_gerando");
      expectTrue("tela 'Gerando PIX...'", bodyNow("Gerando PIX..."));
      auto cri = pedidosDe(api::P_COBRANCA_CRIAR);
      const std::string corpo = cri.size() == 1 ? cri[0].corpo : "";
      expectTrue("POST /cobranca com os itens agrupados (leite x2, café x1)",
                 corpo.find("\"itens\":[{\"produto\":1,\"qtd\":2},{\"produto\":2,\"qtd\":1}]") != std::string::npos ||
                     corpo.find("\"itens\":[{\"produto\":2,\"qtd\":1},{\"produto\":1,\"qtd\":2}]") != std::string::npos);
      const std::string sessao = corpo.size() > 48 ? corpo.substr(11, 36) : "";
      expectTrue("sessão é um UUID v4", sessao.size() == 36 && sessao[14] == '4' && sessao[8] == '-' &&
                                            std::string("89ab").find(sessao[19]) != std::string::npos);
      printf("  corpo: %s\n", corpo.c_str());
      const char* pix = "00020101021226820014br.gov.bcb.pix2560pix.asaas.com/qr/cobv/00000000-0000-0000-0000-0000000000005204000053039865802BR5925SMARTCART6009CURITIBA62070503***6304ABCD";
      simCobranca(api::P_COBRANCA_CRIAR, 200, "aguardando", "venda-1", 2988, pix);
      runUntil(t0 + 9800);
      snap("pix_qr");
      expectTrue("QR com o valor do servidor e 'Aguardando pagamento...'",
                 bodyNow("Pague com PIX") && bodyNow("R$ 29,88") && bodyNow("pagamento...") && bodyNow("Cancelar"));
      expectTrue("QR desenhado com o código do PIX (>= 200 px)", lgfx::g_lastQr == pix && lgfx::g_lastQrW >= 200);
      expectTrue("ainda não consultou", pedidosDe(api::P_COBRANCA_VER).empty());
      runUntil(t0 + 12900);
      auto ver = pedidosDe(api::P_COBRANCA_VER);
      expectTrue("consulta o status em ~3 s", ver.size() == 1 && std::string(ver[0].venda) == "venda-1");
      simCobranca(api::P_COBRANCA_VER, 200, "aguardando", "venda-1");
      runUntil(t0 + 15700);
      expectTrue("uma consulta de cada vez: a próxima só 3 s depois da resposta", pedidosDe(api::P_COBRANCA_VER).size() == 1);
      runUntil(t0 + 16000);
      expectTrue("segunda consulta", pedidosDe(api::P_COBRANCA_VER).size() == 2);
      expectTrue("carrinho intacto enquanto aguarda", cart.unidades() == 3);
      simCobranca(api::P_COBRANCA_VER, 200, "pago", "venda-1");
      runUntil(t0 + 16300);
      snap("pix_pago");
      expectTrue("'Pagamento aprovado!'", bodyNow("Pagamento aprovado!"));
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("eco #PAGO com 3 unidades e o valor do servidor", ch.find("#PAGO,3,2988\n") != std::string::npos);
      expectTrue("carrinho esvaziado", cart.unidades() == 0);
      runUntil(t0 + 20500);
      expectTrue("volta para a lista vazia (as tags pagas continuam no cesto e não voltam)", bodyNow("Carrinho vazio"));
      expectTrue("sem consulta depois de pago", pedidosDe(api::P_COBRANCA_VER).size() == 2);
      expectTrue("log do pagamento", ch.find("#LOG,PAGAMENTO,aguardando -> pago") != std::string::npos);
      break;
    }

    case 13: {  // pagamento: cancelar no QR e carrinho mudando durante o pagamento
      printf("== Cenário 13: Cancelar no QR (DELETE, carrinho intacto) e item saindo durante o QR ==\n");
      const std::vector<uint8_t> leite = epcHex("E2004717D9706426E17E010C"), cafe = epcHex("E2004717DA306426E18A010B");
      sim.field = {{leite, -58, 3000, 120000}, {cafe, -61, 4000, 18000}};  // o café sai do cesto em 18 s
      setup();
      const uint32_t t0 = g_now;
      simResponder(api::R_WIFI, api::P_CATALOGO, true, 0, "ip 10.0.0.2");
      touchScript = {{t0 + 6000, 400, 280},   // [Finalizar]
                     {t0 + 6500, 320, 280},   // [Pagar com PIX]
                     {t0 + 8000, 100, 280},   // [Cancelar] no QR
                     {t0 + 10000, 400, 280},  // [Finalizar]
                     {t0 + 10500, 320, 280}};  // [Pagar com PIX]
      runUntil(t0 + 6800);
      simCobranca(api::P_COBRANCA_CRIAR, 200, "aguardando", "venda-A", 2439, "PIX-A");
      runUntil(t0 + 7500);
      expectTrue("QR na tela", bodyNow("Pague com PIX"));
      runUntil(t0 + 8300);
      snap("pix_cancelando");
      auto del = pedidosDe(api::P_COBRANCA_CANCELAR);
      expectTrue("Cancelar -> DELETE da venda", del.size() == 1 && std::string(del[0].venda) == "venda-A");
      expectTrue("tela 'Cancelando...'", bodyNow("Cancelando..."));
      simCobranca(api::P_COBRANCA_CANCELAR, 200, "cancelado", "venda-A");
      runUntil(t0 + 8800);
      expectTrue("volta para a lista com o carrinho intacto", bodyNow("2 itens") && cart.unidades() == 2);
      expectTrue("aviso 'Pagamento cancelado'", screenNow("Pagamento cancelado"));
      runUntil(t0 + 10800);
      auto cri = pedidosDe(api::P_COBRANCA_CRIAR);
      expectTrue("nova finalização = sessão nova",
                 cri.size() == 2 && std::string(cri[0].corpo).substr(0, 48) != std::string(cri[1].corpo).substr(0, 48));
      simCobranca(api::P_COBRANCA_CRIAR, 200, "aguardando", "venda-B", 2439, "PIX-B");
      for (uint32_t t = t0 + 13000; t < t0 + 25000; t += 3000) {  // responde as consultas: ainda aguardando
        runUntil(t);
        if (pedidosDe(api::P_COBRANCA_VER).size() > (size_t)0 && simRespostas.empty())
          simCobranca(api::P_COBRANCA_VER, 200, "aguardando", "venda-B");
        if (cart.unidades() < 2) break;
      }
      runUntil(t0 + 26000);  // o café sumiu em 18 s; 7 s depois sai do carrinho
      snap("pix_carrinho_mudou");
      del = pedidosDe(api::P_COBRANCA_CANCELAR);
      expectTrue("item saiu durante o QR -> DELETE da venda B", del.size() == 2 && std::string(del[1].venda) == "venda-B");
      simCobranca(api::P_COBRANCA_CANCELAR, 200, "cancelado", "venda-B");
      runUntil(t0 + 26500);
      expectTrue("volta para a lista com o aviso", bodyNow("1 item") && screenNow("Carrinho mudou"));
      const std::string& ch = RFID_ON_UART0 ? g_linkTx : g_out;
      expectTrue("log do cancelamento", ch.find("#LOG,PAGAMENTO,cancelando -> ocioso") != std::string::npos);
      break;
    }

    case 14: {  // pagamento: erros (sem Wi-Fi, timeout, 502, expirado, 409) e itens sem preço
      printf("== Cenário 14: erros do pagamento: sem rede, tentar de novo (mesma sessão / sessão nova), expirado, 409 ==\n");
      const std::vector<uint8_t> leite = epcHex("E2004717D9706426E17E010C");
      sim.field = {{leite, -58, 3000, 120000}, {epcN(1), -60, 40000, 120000}};  // tag sem cadastro entra em 40 s
      setup();
      const uint32_t t0 = g_now;
      touchScript = {{t0 + 5000, 400, 280},   // [Finalizar]
                     {t0 + 5500, 320, 280},   // [Pagar com PIX] sem Wi-Fi
                     {t0 + 7000, 350, 280},   // [Tentar de novo] (Wi-Fi já voltou)
                     {t0 + 9000, 350, 280},   // [Tentar de novo] depois do timeout
                     {t0 + 11000, 350, 280},  // [Tentar de novo] depois do 502
                     {t0 + 17000, 350, 280},  // [Gerar outro PIX]
                     {t0 + 19000, 350, 280},  // toque onde ficaria "Tentar de novo" (não existe no 409)
                     {t0 + 20000, 100, 280},  // [< Voltar]
                     {t0 + 49000, 400, 280},  // [Finalizar] com a tag sem cadastro
                     {t0 + 49500, 320, 280}};  // [Pagar com PIX] bloqueado
      runUntil(t0 + 5800);
      snap("pix_sem_rede");
      expectTrue("sem Wi-Fi: erro na hora, sem pedido na fila",
                 bodyNow("Sem conexao") && bodyNow("Tentar de novo") && pedidosDe(api::P_COBRANCA_CRIAR).empty());
      expectTrue("carrinho intacto", cart.unidades() == 1);
      simResponder(api::R_WIFI, api::P_CATALOGO, true, 0, "ip 10.0.0.2");
      runUntil(t0 + 7300);
      auto cri = pedidosDe(api::P_COBRANCA_CRIAR);
      expectTrue("Tentar de novo -> POST /cobranca", cri.size() == 1 && bodyNow("Gerando PIX..."));
      simCobranca(api::P_COBRANCA_CRIAR, -11, "", "", 0, "", "read Timeout");
      runUntil(t0 + 7800);
      expectTrue("timeout -> 'Sem conexao'", bodyNow("Sem conexao") && bodyNow("Tentar de novo"));
      runUntil(t0 + 9300);
      cri = pedidosDe(api::P_COBRANCA_CRIAR);
      expectTrue("depois de erro de rede: MESMA sessão (o servidor não duplica a venda)",
                 cri.size() == 2 && std::string(cri[0].corpo) == std::string(cri[1].corpo));
      simCobranca(api::P_COBRANCA_CRIAR, 502, "", "", 0, "", "falha ao criar cobranca no asaas");
      runUntil(t0 + 9800);
      snap("pix_502");
      expectTrue("502 -> 'Falha ao gerar o PIX'", bodyNow("Falha ao gerar o PIX") && bodyNow("Tentar de novo"));
      runUntil(t0 + 11300);
      cri = pedidosDe(api::P_COBRANCA_CRIAR);
      expectTrue("depois do 502: sessão NOVA", cri.size() == 3 && std::string(cri[1].corpo) != std::string(cri[2].corpo));
      simCobranca(api::P_COBRANCA_CRIAR, 200, "aguardando", "venda-C", 549, "PIX-C");
      runUntil(t0 + 14500);
      simCobranca(api::P_COBRANCA_VER, 200, "expirado", "venda-C");
      runUntil(t0 + 15000);
      snap("pix_expirado");
      expectTrue("expirado -> 'O PIX expirou' + 'Gerar outro PIX'", bodyNow("O PIX expirou") && bodyNow("Gerar outro PIX"));
      runUntil(t0 + 17300);
      cri = pedidosDe(api::P_COBRANCA_CRIAR);
      expectTrue("Gerar outro PIX: sessão nova", cri.size() == 4 && std::string(cri[2].corpo) != std::string(cri[3].corpo));
      simCobranca(api::P_COBRANCA_CRIAR, 409, "", "", 0, "", "produto indisponivel: Leite Integral 1L");
      runUntil(t0 + 17800);
      snap("pix_409");
      expectTrue("409 -> mensagem do servidor, sem 'Tentar de novo'",
                 bodyNow("Pagamento recusado") && bodyNow("produto indisponivel:") && bodyNow("Leite Integral 1L") &&
                     !bodyNow("Tentar de novo"));
      runUntil(t0 + 19500);
      expectTrue("toque fora de botão não faz nada", pedidosDe(api::P_COBRANCA_CRIAR).size() == 4 && bodyNow("Pagamento recusado"));
      runUntil(t0 + 20500);
      expectTrue("Voltar -> lista com o carrinho intacto", bodyNow("1 item") && cart.unidades() == 1);
      runUntil(t0 + 49300);
      snap("pix_sem_preco");
      expectTrue("item sem preço: aviso e botão desligado", bodyNow("sem preco para") && bodyNow("Pagar com PIX"));
      runUntil(t0 + 50500);
      expectTrue("Pagar com PIX desligado não cobra", pedidosDe(api::P_COBRANCA_CRIAR).size() == 4 && bodyNow("Sua compra"));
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
