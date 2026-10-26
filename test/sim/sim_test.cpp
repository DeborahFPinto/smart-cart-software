// Roda o sketch REAL (yrm100_teste.ino + lcd_ui.h) no PC, contra um módulo YRM100 simulado e
// uma "tela" simulada. Dois modos de ligação (ver run_all.sh):
//   USB   : -DRFID_RX_PIN=35 -DRFID_TX_PIN=22  (UART2; Serial Monitor livre)
//   UART0 : padrão do sketch (RX=3, TX=1; o sketch NÃO pode imprimir no Serial)
//   ./sim_test <cenario> [prefixo_snapshot]
#include "Arduino.h"
#include "LovyanGFX.hpp"
#include "../../yrm100_teste/yrm100_teste.ino"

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
static bool screenHas(const char* text) {
  for (auto& o : lgfx::g_ops)
    if (o.kind == "text" && o.s.find(text) != std::string::npos) return true;
  return false;
}

static std::vector<uint8_t> epcN(uint8_t n) {
  std::vector<uint8_t> e(12, 0);
  e[0] = 0xE2;
  e[11] = n;
  return e;
}

static void runFor(uint32_t ms) {
  const uint32_t end = g_now + ms;
  while (g_now < end) {
    loop();
    g_now++;
    sim_tick();
  }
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
      printf("== Cenário 1: ligação ok, 115200 baud, 2 tags entram/saem ==\n");
      sim.field = {{epcN(1), -55, 6000, 9000}, {epcN(2), -62, 7000, 12000}};
      setup();
      runFor(8500);
      snap("duas_tags");
      expectTrue("tela mostra a tag 1", screenHas("E20000000000000000000001"));
      expectTrue("tela mostra a tag 2", screenHas("E20000000000000000000002"));
      expectTrue("tela mostra '2 tags detectadas'", screenHas("2 tags detectadas"));
      expectTrue("tela mostra o RSSI -55 dBm", screenHas("-55 dBm"));
      runFor(7500);
      snap("fim");
      expect("módulo detectado", "Módulo respondeu a 115200");
      expect("versão lida", "M100 26dBm V1.0");
      expect("sleep desligado", "sleep automático desligado: ok");
      expect("potência ajustada", "potência 20 dBm: ok");
      expect("tag 1 entrou", "[+] TAG E20000000000000000000001  RSSI -55 dBm");
      expect("tag 2 entrou", "[+] TAG E20000000000000000000002  RSSI -62 dBm");
      expect("tag 1 saiu", "[-] TAG E20000000000000000000001  saiu");
      expect("tag 2 saiu", "[-] TAG E20000000000000000000002  saiu");
      expectTrue("módulo ficou com 20 dBm (2000 centi-dBm)", sim.powerCentiDbm == 2000);
      expectTrue("região US (2) configurada", sim.region == 2);
      expectTrue("sleep do módulo = 0", sim.idleMinutes == 0);
      expectTrue("tag 1 anunciada UMA vez só", g_out.find("[+] TAG E20000000000000000000001") ==
                                                  g_out.rfind("[+] TAG E20000000000000000000001"));
      expectTrue("tela voltou a 'Aproxime uma tag' no fim", screenHas("Aproxime uma tag"));
      break;

    case 2:  // módulo falando a 9600
      printf("== Cenário 2: módulo a 9600 baud (auto-detecção) ==\n");
      sim.baud = 9600;
      sim.field = {{epcN(7), -48, 5000, 8000}};
      setup();
      runFor(10000);
      expect("tentou outro baud", "tentando 9600 baud");
      expect("achou a 9600", "Módulo respondeu a 9600 baud");
      expect("leu a tag", "[+] TAG E20000000000000000000007");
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
      expect("e lê a tag", "[+] TAG E20000000000000000000009");
      break;

    case 6:  // comandos pelo Serial Monitor (só no modo UART2)
#if RFID_ON_UART0
      printf("== Cenário 6: não se aplica no modo UART0 (sem Serial Monitor) ==\n");
#else
      printf("== Cenário 6: comandos do Serial Monitor ==\n");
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
      expectTrue("tela mostra o modo CONTINUO em algum momento", screenHas("CONTINUO"));
#endif
      break;
  }

  // Verificações gerais (todos os cenários)
  expectTrue("nenhum texto passou da borda da tela (estimativa)", lgfx::g_overflow == 0);
#if RFID_ON_UART0
  expectTrue("modo UART0: o sketch NUNCA imprimiu no Serial (senão corromperia o módulo)", g_serialPrints == 0);
#endif
  printf("\n\n>>> cenário %d: %s (%d falha(s))\n", sc, fails ? "REPROVADO" : "OK", fails);
  return fails ? 1 : 0;
}
