/*
  SmartCart - Teste de leitura RFID: ESP32-3248S035C + módulo YRM100 (UART) + LCD

  O que este sketch faz:
    1. Abre a UART do ESP32 nos pinos RFID_RX_PIN / RFID_TX_PIN
    2. Fala com o módulo: detecta o baud, lê versão/fabricante, desliga o "sleep",
       ajusta região e potência de RF
    3. Faz inventário contínuo (potência máxima) e monta o CARRINHO (ver carrinho.h):
         - qualquer leitura de uma tag adiciona o produto; tags do mesmo produto viram 1 linha com quantidade
         - tag sem leitura por CART_AUSENCIA_MS = saiu do cesto -> sai do carrinho sozinha
         - na tela: [-] / [+] ajustam a quantidade; [-] com quantidade 1 pergunta se remove
       A tela mostra os itens, os preços (produtos.h, gerado de produtos.json) e o total.
    4. Pisca o LED RGB da placa em verde a cada produto adicionado (opcional)

  DOIS MODOS DE LIGAÇÃO (decididos automaticamente pelos pinos):
    * RFID_RX_PIN=3 / RFID_TX_PIN=1  ("modo UART0", conector P1 VIN/TX/RX/GND)
        - A UART0 é a mesma do USB: o Serial Monitor NÃO pode ser usado (o sketch não imprime
          nada no USB, senão mandaria texto para o módulo). Tudo aparece só na tela.
        - Para GRAVAR o sketch, desconecte o fio do TXD do módulo (ou tire o módulo).
    * Qualquer outro par (ex.: RX=35 / TX=22, conector P3)
        - Usa a UART2; o Serial Monitor (USB, 115200) continua livre e aceita comandos.

  Comandos no Serial Monitor (só no modo UART2; terminar com Enter):
    h ajuda | i info do módulo | l lista tags | s estatísticas | v log de toda leitura
    d dump hexadecimal bruto | p<15..26> potência | r<n> região (2=US, 3=EU)
    m modo contínuo (multi-poll) | b refaz detecção de baud
*/

#include <Arduino.h>
#include <esp_system.h>
#include <stdarg.h>

#include "yrm100_proto.h"
#include "carrinho.h"
#include "produtos.h"

// ============================ CONFIGURAÇÃO ==================================
// (cada valor pode ser sobrescrito por -D na linha de comando; no Arduino IDE, edite aqui)
#ifndef RFID_RX_PIN
#define RFID_RX_PIN 3       // ESP32 RX  <- TXD do módulo   (GPIO3 = RX do conector P1)
#endif
#ifndef RFID_TX_PIN
#define RFID_TX_PIN 1       // ESP32 TX  -> RXD do módulo   (GPIO1 = TX do conector P1)
#endif
//   Alternativa que mantém o USB livre: RX=35 e TX=22 (conector P3).
#ifndef RFID_EN_PIN
#define RFID_EN_PIN -1      // GPIO ligado ao EN do módulo; -1 = EN fixo em nível alto no hardware
#endif
#ifndef RFID_BAUD
#define RFID_BAUD 115200    // padrão de fábrica do YRM100/M100
#endif
#ifndef RFID_REGION
#define RFID_REGION yrm100::REGION_US   // REGION_US (902-928 MHz) ou REGION_EU (865-868 MHz)
#endif
#ifndef RFID_POWER_DBM
// 15..26 dBm. Medido em 13/11/2026 (medicoes/2026-11-13_alcance_*.log), módulo alimentado pela USB do notebook:
// 20 dBm é o que lê MAIS LONGE. Acima disso o módulo lê cada vez menos (26 dBm: 0,7 leitura/s numa tag que a
// 20 dBm dava 12,7/s, e a tag a 70 cm some) e o RSSI das tags não sobe -> a alimentação não sustenta a potência.
// Com uma fonte melhor (power bank direto no VCC do módulo), refaça a varredura: RFID_EXPERIMENTO 2.
#define RFID_POWER_DBM 20
#endif
#ifndef ABSENT_MS
#define ABSENT_MS 4000      // tag sem ser vista por este tempo => removida (1500 dava "sai e volta" falso)
#endif
#define STATUS_EVERY_MS 2000
#define POLL_MIN_INTERVAL_MS 60
#define POLL_TIMEOUT_MS 300
#define UI_REFRESH_MS 150   // período de atualização da tela
#ifndef USE_RGB_LED
#define USE_RGB_LED 1       // LED RGB da placa (ativo em nível BAIXO): R=4, G=16, B=17
#endif
#define LED_R 4
#define LED_G 16
#define LED_B 17
#ifndef USE_LCD
#define USE_LCD 1           // 0 = sem tela (não precisa da biblioteca LovyanGFX)
#endif
// Ajustes da tela (ver README): LCD_ROTATION 1 ou 3 = paisagem; 5/7 = paisagem espelhada.
//   LCD_RGB_ORDER: troque 0<->1 se vermelho e azul aparecerem trocados.
//   LCD_INVERT: troque 0<->1 se as cores aparecerem invertidas (fundo claro no lugar de escuro).
#ifndef LCD_ROTATION
#define LCD_ROTATION 1
#endif
#ifndef LCD_RGB_ORDER
#define LCD_RGB_ORDER 0
#endif
#ifndef LCD_INVERT
#define LCD_INVERT 0
#endif
#ifndef LCD_BRIGHTNESS
#define LCD_BRIGHTNESS 200  // 0..255
#endif
// Eco para o PC: linhas "#TAG+,<EPC>,<RSSI>" / "#TAG-,<EPC>,<leituras>,<RSSI máx>" / "#READY,<baud>,<dBm>".
//   Modo UART2: vão pelo USB junto com o resto do log.
//   Modo UART0: vão pela linha TX (GPIO1), que chega ao PC e TAMBÉM ao módulo. São só ASCII (nunca 0xBB),
//   então o módulo as descarta como ruído. Ponha 0 se suspeitar que atrapalham o módulo.
#ifndef UART0_ECHO
#define UART0_ECHO 1
#endif
// 1 = manda também "#R,<EPC>,<RSSI>" a CADA leitura (para medir a distribuição de RSSI no PC;
// ver tools/medir_rssi.py). Gera ~30 bytes por leitura na linha TX.
#ifndef RFID_ECHO_READS
#define RFID_ECHO_READS 1
#endif
// 1 = começa direto no inventário contínuo (multi-poll): o módulo lê sem parar, sem esperar um comando por
// leitura. 0 = inventário simples (1 comando a cada 60 ms). No modo UART2 dá para alternar com 'm'.
#ifndef RFID_START_MULTI
#define RFID_START_MULTI 1
#endif
// Remoção automática: uma tag do carrinho que fica CART_AUSENCIA_MS sem ser lida "saiu do cesto" e sai do
// carrinho virtual. A leitura é intermitente: tempo curto demais remove produtos que continuam no cesto.
// Para escolher o valor: grave as leituras com tools/medir_rssi.py e rode tools/analisar_lacunas.py.
#ifndef CART_AUTO_REMOVER
#define CART_AUTO_REMOVER 1
#endif
#ifndef CART_AUSENCIA_MS
#define CART_AUSENCIA_MS 10000
#endif
// 1 = firmware de DIAGNÓSTICO de alcance (experimento_alcance.h): alterna sozinho entre região, potência, modo
// de inventário e eco a cada 10 s e manda um resumo de cada janela ao PC (tools/experimento_alcance.py).
#ifndef RFID_EXPERIMENTO
#define RFID_EXPERIMENTO 0
#endif
// ============================================================================

#define RFID_ON_UART0 ((RFID_RX_PIN) == 3 && (RFID_TX_PIN) == 1)
#if RFID_ON_UART0
#define RFID Serial   // UART0: mesma UART do USB. NUNCA usar Serial.print neste modo!
#else
#define RFID Serial2
#endif

#include "lcd_ui.h"
#include "ui_carrinho.h"

static const uint32_t BAUD_CANDIDATES[] = {115200, 9600, 57600, 38400, 19200};

static yrm100::Parser parser;
static uint32_t currentBaud = RFID_BAUD;

// ---- estado do módulo ----
static bool moduleOk = false;
static bool searching = false;
static bool multiMode = false;
static bool startInMulti = RFID_START_MULTI;  // variável (e não só #define) para o simulador poder mudar
static bool verbose = false;
static bool ecoLeituras = RFID_ECHO_READS;  // "#R" a cada leitura (o experimento de alcance liga/desliga)
static bool dumpRaw = false;
static int powerDbm = RFID_POWER_DBM;
static const char* diagHint = "";

// ---- estatísticas ----
static uint32_t rxBytes = 0, tagReads = 0, noTagFrames = 0, pollsSent = 0;
static uint32_t lastRxByteMs = 0, lastFrameMs = 0;

// ---- última tag lida (para a tela) ----
static char lastEpcStr[2 * yrm100::MAX_EPC + 1] = "";
static int lastRssiVal = 0;

// ---- última resposta de comando (para request()) ----
static struct {
  bool ready = false;
  uint8_t cmd = 0;
  uint16_t plen = 0;
  uint8_t pl[yrm100::MAX_FRAME] = {0};
} resp;

// ---- tabela de tags ----
struct TagEntry {
  bool used = false;
  bool present = false;
  uint8_t epc[yrm100::MAX_EPC] = {0};
  uint8_t epcLen = 0;
  int8_t rssi = 0, rssiMax = -127;
  uint32_t firstSeen = 0, lastSeen = 0, reads = 0;
};
#define DIAG_MAX_TAGS 24
static TagEntry tags[DIAG_MAX_TAGS];

// ---- carrinho ----
static carrinho::Carrinho cart;

// ---- LED ----
static uint32_t ledOffAt = 0;

// ---- controle de polling ----
static bool pollOutstanding = false;
static uint32_t lastPollMs = 0;

// Resultado da detecção do módulo. Fica aqui em cima (antes da 1ª função) porque a Arduino IDE gera
// protótipos automáticos no início do sketch; se o tipo fosse declarado depois, a compilação falharia.
enum ProbeResult { PROBE_OK, PROBE_NO_BYTES, PROBE_GARBAGE };

// ================================ saída/log ==================================
// say(): USB (se livre) + log da tela.   usb(): só USB (detalhes; some no modo UART0).
static void (*sayHook)(const char*) = nullptr;  // gancho usado só pelo simulador de testes
static void (*tagHook)(const yrm100::Tag&) = nullptr;  // gancho de cada leitura (experimento de alcance)

static void emitUsb(const char* s) {
#if !RFID_ON_UART0
  Serial.print(s);
#else
  (void)s;
#endif
}

static void uiTick(bool force = false);
#if RFID_EXPERIMENTO
static void expInicio();  // experimento_alcance.h
#endif

// Linha de dados para o PC (ver UART0_ECHO). Só ASCII imprimível: nunca 0xBB (início de frame) nem '~' (0x7E).
static void echo(const char* fmt, ...) {
#if !RFID_ON_UART0 || UART0_ECHO
  char buf[320];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  for (int i = 0; i < n; i++)
    if ((uint8_t)buf[i] >= 0x7E) buf[i] = '?';
  buf[n] = '\0';
#if RFID_ON_UART0
  RFID.write((const uint8_t*)buf, (size_t)n);  // mesma linha do módulo: ele ignora (não começa com 0xBB)
#else
  emitUsb(buf);
  if (sayHook) sayHook(buf);
#endif
#else
  (void)fmt;
#endif
}

static void say(const char* fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  emitUsb(buf);
  uiLog(buf);
  if (sayHook) sayHook(buf);
  uiTick(true);
}

static void usb(const char* fmt, ...) {
#if !RFID_ON_UART0
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  emitUsb(buf);
  if (sayHook) sayHook(buf);
#else
  (void)fmt;
#endif
}

// ============================== utilidades ==================================
static void ledWrite(bool r, bool g, bool b) {
#if USE_RGB_LED
  digitalWrite(LED_R, r ? LOW : HIGH);  // ativo em nível baixo
  digitalWrite(LED_G, g ? LOW : HIGH);
  digitalWrite(LED_B, b ? LOW : HIGH);
#else
  (void)r; (void)g; (void)b;
#endif
}

static void ledFlashGreen(uint32_t ms = 150) {
  ledWrite(false, true, false);
  ledOffAt = millis() + ms;
}

static void printHexLine(const char* prefix, const uint8_t* p, size_t n) {
  char s[3 * yrm100::MAX_FRAME + 4];
  yrm100::toHex(p, n, s, sizeof s, ' ');
  usb("%s%s\n", prefix, s);
}

static void epcToStr(const TagEntry& t, char* out, size_t cap) {
  yrm100::toHex(t.epc, t.epcLen, out, cap);
}

// ============================== produtos ====================================
// Índice do produto da tag em PRODUTOS (produtos.h), ou carrinho::SEM_PRODUTO se ela não está cadastrada.
static int produtoDaTag(const uint8_t* epc, uint8_t len) {
  char s[2 * yrm100::MAX_EPC + 1];
  yrm100::toHex(epc, len, s, sizeof s);
  for (int i = 0; i < N_TAGS_PRODUTOS; i++)
    if (strcmp(TAGS_PRODUTOS[i].epc, s) == 0) return TAGS_PRODUTOS[i].produto;
  return carrinho::SEM_PRODUTO;
}

// Nome, preço unitário (centavos; -1 = sem preço) e EPC (hex) de uma linha do carrinho.
// Funciona também com a linha recém-removida (os dados ficam no slot) para os avisos.
static int32_t infoLinha(int li, char* nome, size_t nomeCap, char* epc, size_t epcCap) {
  const carrinho::Linha& l = cart.linhas[li];
  yrm100::toHex(l.epc, l.epcLen, epc, epcCap);
  const Produto* p = (l.produto >= 0 && l.produto < N_PRODUTOS) ? &PRODUTOS[l.produto] : nullptr;
  const size_t n = strlen(epc);
  if (p && p->nome[0]) snprintf(nome, nomeCap, "%s", p->nome);
  else snprintf(nome, nomeCap, "Tag %s", epc + (n > 6 ? n - 6 : 0));
  return p ? p->centavos : -1;
}

static void precoTexto(int32_t centavos, char* out, size_t cap) {
  if (centavos < 0) snprintf(out, cap, "R$ --");
  else cuBRL(centavos, out, cap);
}

// ================================== tela =====================================
static CartView cartView;  // estático: ~5 KB, grande demais para a pilha

static void buildCartView(CartView& v) {
  v.agora = millis();
  v.moduloOk = moduleOk;
  v.potenciaDbm = powerDbm;
  v.totalCentavos = 0;
  v.semPreco = 0;
  v.unidades = 0;
  v.n = 0;
  char epc[2 * yrm100::MAX_EPC + 1];
  bool taken[carrinho::MAX_LINHAS] = {false};
  while (v.n < CART_UI_MAX) {  // a linha mais recente primeiro
    int best = -1;
    for (int i = 0; i < carrinho::MAX_LINHAS; i++) {
      const carrinho::Linha& l = cart.linhas[i];
      if (!l.usada || taken[i]) continue;
      if (best < 0 || l.id > cart.linhas[best].id) best = i;
    }
    if (best < 0) break;
    taken[best] = true;
    const carrinho::Linha& l = cart.linhas[best];
    CartUiItem& r = v.itens[v.n++];
    r.idx = best;
    r.id = l.id;
    r.qtd = l.qtd;
    r.adicionadoEm = l.adicionadoEm;
    const int32_t c = infoLinha(best, r.nome, sizeof r.nome, epc, sizeof epc);
    precoTexto(c, r.precoUnit, sizeof r.precoUnit);
    precoTexto(c < 0 ? -1 : c * l.qtd, r.preco, sizeof r.preco);
    const size_t n = strlen(epc);
    snprintf(r.epcFim, sizeof r.epcFim, "%s", epc + (n > 8 ? n - 8 : 0));
    v.unidades += l.qtd;
    if (c < 0) v.semPreco += l.qtd;
    else v.totalCentavos += c * l.qtd;
  }
}

static void buildUi(UiState& s) {
  s.moduleOk = moduleOk;
  s.searching = searching;
  s.multi = multiMode;
  s.baud = currentBaud;
  s.powerDbm = powerDbm;
  s.hint = diagHint;
  s.totalReads = tagReads;
  strncpy(s.lastEpc, lastEpcStr, sizeof s.lastEpc - 1);
  s.lastRssi = lastRssiVal;
  s.present = 0;
  s.shown = 0;
  bool taken[DIAG_MAX_TAGS] = {false};
  for (auto& e : tags)
    if (e.used && e.present) s.present++;
  // mostra as tags presentes na ordem de chegada (ordem estável, sem "pular" linhas)
  while (s.shown < UI_MAX_ROWS) {
    int best = -1;
    for (int i = 0; i < DIAG_MAX_TAGS; i++) {
      if (!tags[i].used || !tags[i].present || taken[i]) continue;
      if (best < 0 || tags[i].firstSeen < tags[best].firstSeen) best = i;
    }
    if (best < 0) break;
    taken[best] = true;
    epcToStr(tags[best], s.rows[s.shown].epc, sizeof s.rows[s.shown].epc);
    s.rows[s.shown].rssi = tags[best].rssi;
    s.shown++;
  }
}

static uint32_t lastUiMs = 0;
static bool inUiTick = false;
static void uiTick(bool force) {
#if USE_LCD
  if (inUiTick) return;
  if (!force && millis() - lastUiMs < UI_REFRESH_MS) return;
  inUiTick = true;
  lastUiMs = millis();
  // Módulo fora do ar (ou o usuário abriu o diagnóstico) -> tela técnica; senão, a tela do carrinho.
  static bool eraDiag = true;
  const bool diag = !moduleOk || searching || cartUiNoDiag();
  if (diag) {
    if (!eraDiag) uiDiagReset(moduleOk && cartUiNoDiag());
    UiState s;
    buildUi(s);
    uiRender(s);
  } else {
    if (eraDiag) cartUiInvalidar();
    buildCartView(cartView);
    cartUiRender(cartView);
  }
  eraDiag = diag;
  inUiTick = false;
#else
  (void)force;
#endif
}

// ============================ envio / recepção ==============================
static void sendCmd(uint8_t cmd, const uint8_t* payload = nullptr, uint16_t plen = 0) {
  uint8_t buf[32];
  const size_t n = yrm100::buildCommand(cmd, payload, plen, buf, sizeof buf);
  if (!n) return;
  if (dumpRaw) printHexLine("TX> ", buf, n);
  RFID.write(buf, n);
  RFID.flush();
}

// buffer do dump bruto de RX (agrupa bytes que chegam juntos)
static uint8_t rawBuf[96];
static size_t rawLen = 0;
static void rawFlush() {
  if (rawLen) {
    printHexLine("RX< ", rawBuf, rawLen);
    rawLen = 0;
  }
}

static TagEntry* findOrAddTag(const yrm100::Tag& t, bool& isNew) {
  isNew = false;
  TagEntry* freeSlot = nullptr;
  for (auto& e : tags) {
    if (e.used && e.epcLen == t.epcLen && memcmp(e.epc, t.epc, t.epcLen) == 0) return &e;
    if (!e.used && !freeSlot) freeSlot = &e;
  }
  if (!freeSlot) {  // tabela cheia: recicla a que está há mais tempo sem ser vista
    freeSlot = &tags[0];
    for (auto& e : tags)
      if (e.lastSeen < freeSlot->lastSeen) freeSlot = &e;
  }
  *freeSlot = TagEntry();
  freeSlot->used = true;
  freeSlot->epcLen = t.epcLen;
  memcpy(freeSlot->epc, t.epc, t.epcLen);
  isNew = true;
  return freeSlot;
}

// Linhas para o PC (tools/monitor_carrinho.py):
//   #ADD,<EPC>,<RSSI>,<qtd>   #AUTO,<EPC da tag>,<ms sem leitura>,<qtd>   #QTD,<EPC da linha>,<qtd>   #DEL,<EPC da linha>
static void onCartEvent(const carrinho::Evento& ev) {
  if (ev.tipo == carrinho::EV_NADA) return;
  char nome[32] = "", epc[2 * yrm100::MAX_EPC + 1] = "", preco[20] = "";
  if (ev.linha >= 0) precoTexto(infoLinha(ev.linha, nome, sizeof nome, epc, sizeof epc), preco, sizeof preco);
  char t[64];
  switch (ev.tipo) {
    case carrinho::EV_ADICIONADO: {
      char epcTag[2 * yrm100::MAX_EPC + 1];
      const carrinho::Tag& tg = cart.tags[ev.tag];
      yrm100::toHex(tg.epc, tg.epcLen, epcTag, sizeof epcTag);
      if (ev.novaLinha) say("[+] %s  %s\n", nome, preco);
      else say("[+] %s  qtd %d\n", nome, ev.qtd);
      echo("#ADD,%s,%d,%d\n", epcTag, lastRssiVal, ev.qtd);
      ledFlashGreen();
      if (ev.novaLinha) snprintf(t, sizeof t, "+ %s  %s", nome, preco);
      else snprintf(t, sizeof t, "+ %s  (%d)", nome, ev.qtd);
      cartUiToast(t, K_BRAND, millis() + 2500);
      cartUiDestacar(cart.linhas[ev.linha].id, millis() + 2500);
      break;
    }
    case carrinho::EV_AUTO_REMOVIDO: {
      char epcTag[2 * yrm100::MAX_EPC + 1];
      const carrinho::Tag& tg = cart.tags[ev.tag];
      yrm100::toHex(tg.epc, tg.epcLen, epcTag, sizeof epcTag);
      const unsigned long s = (unsigned long)(ev.ausenteMs / 1000);
      if (ev.linhaRemovida) say("[auto] %s saiu do carrinho (%lu s sem leitura)\n", nome, s);
      else say("[auto] %s: qtd %d (%lu s sem leitura)\n", nome, ev.qtd, s);
      echo("#AUTO,%s,%lu,%d\n", epcTag, (unsigned long)ev.ausenteMs, ev.qtd);
      if (ev.linhaRemovida) snprintf(t, sizeof t, "%s saiu do carrinho", nome);
      else snprintf(t, sizeof t, "%s: agora %d", nome, ev.qtd);
      cartUiToast(t, K_ORANGE, millis() + 2500);
      break;
    }
    case carrinho::EV_QTD:
      say("%s: qtd %d\n", nome, ev.qtd);
      echo("#QTD,%s,%d\n", epc, ev.qtd);
      break;
    case carrinho::EV_REMOVIDO:
      say("[-] %s removido\n", nome);
      echo("#DEL,%s\n", epc);
      snprintf(t, sizeof t, "- %s removido", nome);
      cartUiToast(t, K_ORANGE, millis() + 2500);
      break;
    default:
      break;
  }
  uiTick(true);
}

// Ações vindas da tela de toque.
static void onUiAction(const CartUiResultado& r) {
  const uint32_t now = millis();
  switch (r.acao) {
    case UA_MAIS:
      onCartEvent(cart.mais(r.idx, now));
      break;
    case UA_MENOS:
      onCartEvent(cart.menos(r.idx, now));
      break;
    case UA_REMOVER:
      onCartEvent(cart.removerLinha(r.idx));
      break;
    case UA_PAGO: {
      buildCartView(cartView);
      echo("#PAGO,%d,%ld\n", cartView.unidades, (long)cartView.totalCentavos);
      say("Pagamento confirmado (simulado): carrinho esvaziado\n");
      cart.limpar();
      cartUiObrigado(now + 3500);
      break;
    }
    default:
      break;
  }
  uiTick(true);
}

static void pollTouch() {
  static bool estava = false;
  static uint32_t ultimoToque = 0, ultimaLeituraToque = 0;
  if (millis() - ultimaLeituraToque < 20) return;  // ~50 leituras/s do GT911
  ultimaLeituraToque = millis();
  int x = 0, y = 0;
  const bool agora = uiGetTouch(x, y);
  if (agora && !estava && millis() - ultimoToque > 180) {
    ultimoToque = millis();
    echo("#T,%d,%d\n", x, y);  // coordenadas do toque (para conferir a calibração pelo PC)
    if (cartUiNoDiag()) {
      if (y < 44) {  // topo da tela de diagnóstico = voltar
        cartUiSairDiag();
        uiTick(true);
      }
    } else if (moduleOk && !searching) {
      buildCartView(cartView);
      onUiAction(cartUiToque(x, y, cartView));
    }
  }
  estava = agora;
}

static void onTag(const yrm100::Tag& t) {
  tagReads++;
  const uint32_t now = millis();
  bool isNew;
  TagEntry* e = findOrAddTag(t, isNew);
  const bool reappeared = !isNew && !e->present;
  if (isNew || reappeared) e->firstSeen = now;
  e->lastSeen = now;
  e->rssi = t.rssi;
  if (t.rssi > e->rssiMax) e->rssiMax = t.rssi;
  e->reads++;
  e->present = true;

  char epc[2 * yrm100::MAX_EPC + 1];
  epcToStr(*e, epc, sizeof epc);
  strncpy(lastEpcStr, epc, sizeof lastEpcStr - 1);
  lastRssiVal = t.rssi;
  if (ecoLeituras) echo("#R,%s,%d\n", epc, t.rssi);
  if (tagHook) tagHook(t);
  onCartEvent(cart.leitura(t.epc, t.epcLen, produtoDaTag(t.epc, t.epcLen), now));
  if (isNew || reappeared) {
    usb("[+] TAG %s  RSSI %d dBm\n", epc, t.rssi);  // presença (diagnóstico); a tela mostra o carrinho
    echo("#TAG+,%s,%d\n", epc, t.rssi);
    usb("    PC %04X  CRC %04X\n", t.pc, t.crc);
  } else if (verbose) {
    usb("    leitura %s  RSSI %d dBm  (#%lu)\n", epc, t.rssi, (unsigned long)e->reads);
  }
}

static void onFrame(const yrm100::Frame& f) {
  lastFrameMs = millis();
  yrm100::Tag t;
  if (yrm100::parseTagNotice(f, t)) {
    pollOutstanding = false;
    onTag(t);
    return;
  }
  if (yrm100::isNoTag(f)) {
    pollOutstanding = false;
    noTagFrames++;
    return;
  }
  if (f.type == yrm100::TYPE_RESPONSE) {  // resposta a um comando de configuração
    resp.cmd = f.cmd;
    resp.plen = f.plen < sizeof resp.pl ? f.plen : sizeof resp.pl;
    memcpy(resp.pl, f.payload, resp.plen);
    resp.ready = true;
    if (dumpRaw) usb("    resposta cmd=0x%02X PL=%u\n", f.cmd, f.plen);
    return;
  }
  if (dumpRaw) usb("    frame ignorado type=0x%02X cmd=0x%02X PL=%u\n", f.type, f.cmd, f.plen);
}

// Lê tudo que chegou na UART e alimenta o parser
static void pumpRx() {
  while (RFID.available()) {
    const uint8_t b = (uint8_t)RFID.read();
    rxBytes++;
    lastRxByteMs = millis();
    if (dumpRaw) {
      if (rawLen < sizeof rawBuf) rawBuf[rawLen++] = b;
      if (rawLen == sizeof rawBuf) rawFlush();
    }
    if (parser.feed(b)) onFrame(parser.frame());
    while (parser.next()) onFrame(parser.frame());
  }
  // frame incompleto parado há muito tempo -> descarta
  if (parser.pending() && millis() - lastRxByteMs > 80) parser.reset();
  if (dumpRaw && rawLen && millis() - lastRxByteMs > 4) rawFlush();
}

// Envia um comando e espera a resposta correspondente (ou erro 0xFF)
static bool request(uint8_t cmd, const uint8_t* payload, uint16_t plen, uint32_t timeoutMs = 400) {
  // se um inventário simples ainda está em andamento, espera ele terminar antes de falar de novo
  const uint32_t w0 = millis();
  while (!multiMode && pollOutstanding && millis() - w0 < POLL_TIMEOUT_MS) {
    pumpRx();
    delay(1);
  }
  resp.ready = false;
  sendCmd(cmd, payload, plen);
  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    pumpRx();
    if (resp.ready) {
      if (resp.cmd == cmd || resp.cmd == yrm100::CMD_ERROR) return true;
      resp.ready = false;
    }
    delay(1);
  }
  return false;
}

// ========================== comandos do módulo ==============================
static bool getInfo(uint8_t which, char* out, size_t cap) {
  if (!request(yrm100::CMD_INFO, &which, 1) || resp.cmd != yrm100::CMD_INFO || resp.plen < 2) return false;
  size_t n = resp.plen - 1;  // payload[0] = tipo de informação; o resto é ASCII
  if (n > cap - 1) n = cap - 1;
  memcpy(out, resp.pl + 1, n);
  out[n] = '\0';
  return true;
}

static bool setPower(int dbm) {
  if (dbm < 15) dbm = 15;
  if (dbm > 26) dbm = 26;
  const uint16_t v = (uint16_t)(dbm * 100);  // unidade: 0,01 dBm
  const uint8_t pl[2] = {(uint8_t)(v >> 8), (uint8_t)(v & 0xFF)};
  const bool ok = request(yrm100::CMD_SET_POWER, pl, 2) && resp.cmd == yrm100::CMD_SET_POWER && resp.plen >= 1 &&
                  resp.pl[0] == 0x00;
  if (ok) powerDbm = dbm;
  return ok;
}

static bool getPower(float& dbm) {
  if (!request(yrm100::CMD_GET_POWER, nullptr, 0) || resp.cmd != yrm100::CMD_GET_POWER || resp.plen < 2) return false;
  dbm = ((resp.pl[0] << 8) | resp.pl[1]) / 100.0f;
  return true;
}

static bool setRegion(uint8_t region) {
  return request(yrm100::CMD_SET_REGION, &region, 1) && resp.cmd == yrm100::CMD_SET_REGION && resp.plen >= 1 &&
         resp.pl[0] == 0x00;
}

static bool disableIdleSleep() {
  const uint8_t zero = 0x00;  // 0 = sem sleep automático
  return request(yrm100::CMD_SET_IDLE, &zero, 1) && resp.cmd == yrm100::CMD_SET_IDLE;
}

static void printModuleInfo() {
  char s[48];
  if (getInfo(0x00, s, sizeof s)) say("  Hardware   : %s\n", s);
  if (getInfo(0x01, s, sizeof s)) say("  Software   : %s\n", s);
  if (getInfo(0x02, s, sizeof s)) say("  Fabricante : %s\n", s);
  float p;
  if (getPower(p)) say("  Potência RF: %.2f dBm\n", p);
}

// ====================== detecção do módulo / baud rate ======================
static void openRfidSerial(uint32_t baud) {
  RFID.end();
  RFID.setRxBufferSize(1024);
  RFID.begin(baud, SERIAL_8N1, RFID_RX_PIN, RFID_TX_PIN);
  currentBaud = baud;
  delay(20);
  while (RFID.available()) RFID.read();
  parser.reset();
}

static ProbeResult probeModule(int attempts = 3) {
  const uint32_t before = rxBytes;
  for (int i = 0; i < attempts; i++) {
    if (i > 0) {  // o módulo pode estar dormindo: qualquer byte o acorda (e é descartado por ele)
      RFID.write((uint8_t)0x00);
      RFID.flush();
      delay(500);
    }
    char s[48];
    if (getInfo(0x00, s, sizeof s)) return PROBE_OK;
  }
  return rxBytes > before ? PROBE_GARBAGE : PROBE_NO_BYTES;
}

static bool connectModule(bool scanBauds) {
  moduleOk = false;
  searching = true;
  diagHint = "";
  say("Procurando o módulo em %lu baud (RX=GPIO%d, TX=GPIO%d)...\n", (unsigned long)currentBaud, RFID_RX_PIN,
      RFID_TX_PIN);
  openRfidSerial(currentBaud);
  ProbeResult r = probeModule();
  if (r != PROBE_OK && scanBauds) {
    for (uint32_t baud : BAUD_CANDIDATES) {
      if (baud == currentBaud) continue;
      say("  sem resposta; tentando %lu baud...\n", (unsigned long)baud);
      openRfidSerial(baud);
      const ProbeResult rr = probeModule(2);
      if (rr == PROBE_OK) {
        r = PROBE_OK;
        break;
      }
      if (rr == PROBE_GARBAGE) r = PROBE_GARBAGE;
    }
  }
  searching = false;
  if (r == PROBE_OK) {
    moduleOk = true;
    say("Módulo respondeu a %lu baud.\n", (unsigned long)currentBaud);
    return true;
  }

  say("*** O módulo NÃO respondeu. ***\n");
  if (r == PROBE_NO_BYTES) {
    diagHint = "Nenhum byte no RX: ver 5V, GND, EN e TX/RX";
    say("Nenhum byte chegou no RX. Confira, nesta ordem:\n");
    say("  1) Alimentação do módulo: VCC em 5V (3,7-5V) e GND comum com o ESP32.\n");
    say("  2) Pino EN do módulo em nível alto (>1,5V).\n");
    say("  3) TXD do módulo -> GPIO%d (RX do ESP32) e RXD do módulo <- GPIO%d (TX do ESP32).\n", RFID_RX_PIN,
        RFID_TX_PIN);
    say("     Se TX/RX estiverem trocados, inverta os fios (ou os #define).\n");
    say("  4) Os GPIOs usados são realmente os do seu conector? (ver README).\n");
  } else {
    diagHint = "Bytes invalidos: baud, ruido ou GND";
    say("Chegaram bytes, mas nenhum frame válido: baud errado, ruído ou GND sem referência comum.\n");
    say("Use 'd' (no Serial Monitor) para ver o dump hexadecimal bruto.\n");
  }
  return false;
}

static void configureModule() {
  say("Módulo:\n");
  printModuleInfo();
  say("  sleep automático desligado: %s\n", disableIdleSleep() ? "ok" : "sem resposta");
  say("  região %u: %s\n", (unsigned)RFID_REGION, setRegion(RFID_REGION) ? "ok" : "FALHOU");
  say("  potência %d dBm: %s\n", RFID_POWER_DBM, setPower(RFID_POWER_DBM) ? "ok" : "FALHOU");
  float p;
  if (getPower(p)) {
    say("  potência lida de volta: %.2f dBm\n", p);
    powerDbm = (int)(p + 0.5f);  // mostra (tela e #READY) o que o módulo REALMENTE usa
  }
  cart.cfg.autoRemover = CART_AUTO_REMOVER;
  cart.cfg.ausenciaMs = CART_AUSENCIA_MS;
  if (cart.cfg.autoRemover) say("  remocao automatica: %lu s sem leitura\n", (unsigned long)(cart.cfg.ausenciaMs / 1000));
  else say("  remocao automatica: desligada\n");
  echo("#CFG,%d,%lu\n", (int)cart.cfg.autoRemover, (unsigned long)cart.cfg.ausenciaMs);
}

// ============================ polling de tags ===============================
static void startMulti() {
  const uint8_t pl[3] = {0x22, 0xFF, 0xFF};  // 65535 inventários seguidos
  sendCmd(yrm100::CMD_MULTI_POLL, pl, 3);
  lastPollMs = millis();  // (não mexe em lastFrameMs: senão o aviso de "módulo mudo" nunca dispararia)
  pollsSent++;
}

static void stopMulti() {
  sendCmd(yrm100::CMD_STOP_POLL);
  const uint32_t t0 = millis();
  while (millis() - t0 < 300) {  // esvazia o que ainda estiver chegando
    pumpRx();
    delay(1);
  }
  resp.ready = false;
  pollOutstanding = false;
}

static void doPolling() {
  const uint32_t now = millis();
  if (multiMode) {
    // re-arma se o módulo ficou em silêncio (terminou os 65535 ciclos ou foi resetado)
    if (now - lastFrameMs > 1500 && now - lastPollMs > 1500) startMulti();
    return;
  }
  if (pollOutstanding && now - lastPollMs > POLL_TIMEOUT_MS) pollOutstanding = false;
  if (!pollOutstanding && now - lastPollMs >= POLL_MIN_INTERVAL_MS) {
    sendCmd(yrm100::CMD_SINGLE_POLL);
    pollOutstanding = true;
    lastPollMs = now;
    pollsSent++;
  }
}

static void checkAbsent() {
  const uint32_t now = millis();
  for (auto& e : tags) {
    if (e.used && e.present && now - e.lastSeen > ABSENT_MS) {
      e.present = false;
      char epc[2 * yrm100::MAX_EPC + 1];
      epcToStr(e, epc, sizeof epc);
      usb("[-] TAG %s  saiu\n", epc);
      echo("#TAG-,%s,%lu,%d\n", epc, (unsigned long)e.reads, e.rssiMax);
      usb("    %lu leituras, RSSI máx %d dBm\n", (unsigned long)e.reads, e.rssiMax);
    }
  }
}

static void listTags() {
  const uint32_t now = millis();
  int present = 0;
  for (auto& e : tags)
    if (e.used && e.present) present++;
  usb("--- %d tag(s) presente(s) ---\n", present);
  for (auto& e : tags) {
    if (!e.used || !e.present) continue;
    char epc[2 * yrm100::MAX_EPC + 1];
    epcToStr(e, epc, sizeof epc);
    usb("  %s  RSSI %4d dBm (máx %d)  leituras %lu  há %lu ms\n", epc, e.rssi, e.rssiMax, (unsigned long)e.reads,
        (unsigned long)(now - e.lastSeen));
  }
}

static void printStats() {
  usb("--- estatísticas ---\n");
  usb("  baud %lu | modo %s | potência %d dBm\n", (unsigned long)currentBaud,
      multiMode ? "contínuo (multi-poll)" : "simples", powerDbm);
  usb("  bytes RX %lu | frames válidos %lu | leituras de tag %lu | 'sem tag' %lu | polls %lu\n",
      (unsigned long)rxBytes, (unsigned long)parser.goodFrames, (unsigned long)tagReads, (unsigned long)noTagFrames,
      (unsigned long)pollsSent);
  usb("  erros: checksum %lu | framing %lu | bytes de ruído %lu\n", (unsigned long)parser.badChecksum,
      (unsigned long)parser.badFraming, (unsigned long)parser.noiseBytes);
}

// ============================ comandos via USB ==============================
#if !RFID_ON_UART0
static void printHelp() {
  usb("Comandos: h ajuda | i info módulo | l lista tags | s estatísticas | v log de toda leitura\n");
  usb("          d dump hex bruto | p<dBm> potência (15-26) | r<n> região (2=US,3=EU)\n");
  usb("          m alterna inventário simples/contínuo | b refaz detecção de baud\n");
}

static void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  const char c = line.charAt(0);
  const String arg = line.substring(1);
  const bool needIdle = (c == 'i' || c == 'p' || c == 'r');
  if (needIdle && multiMode) {
    say("Esse comando exige o modo simples; digite 'm' para sair do modo contínuo.\n");
    return;
  }
  switch (c) {
    case 'h': case '?': printHelp(); break;
    case 'i': printModuleInfo(); break;
    case 'l': listTags(); break;
    case 's': printStats(); break;
    case 'v': verbose = !verbose; say("log de toda leitura: %s\n", verbose ? "ligado" : "desligado"); break;
    case 'd': dumpRaw = !dumpRaw; rawFlush(); say("dump hex: %s\n", dumpRaw ? "ligado" : "desligado"); break;
    case 'p': {
      const int v = arg.toInt();
      if (v < 15 || v > 26) { say("Use p15 .. p26\n"); break; }
      say("potência %d dBm: %s\n", v, setPower(v) ? "ok" : "FALHOU");
      break;
    }
    case 'r': {
      const int v = arg.toInt();
      if (v < 1 || v > 6) { say("Use r2 (US) ou r3 (EU)\n"); break; }
      say("região %d: %s\n", v, setRegion((uint8_t)v) ? "ok" : "FALHOU");
      break;
    }
    case 'm':
      if (!multiMode) {
        multiMode = true;
        startMulti();
        say("modo contínuo (multi-poll) ligado\n");
      } else {
        stopMulti();
        multiMode = false;
        say("modo simples ligado\n");
      }
      break;
    case 'b':
      if (multiMode) { stopMulti(); multiMode = false; }
      if (connectModule(true)) configureModule();
      break;
    default: say("comando desconhecido: '%s' (h = ajuda)\n", line.c_str());
  }
}

static void handleUsb() {
  static String line;
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      handleCommand(line);
      line = "";
    } else if (line.length() < 32) {
      line += ch;
    }
  }
}
#endif  // !RFID_ON_UART0

// ================================ setup/loop ================================
static const char* resetReasonText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "reset por software";
    case ESP_RST_PANIC: return "PANIC (exceção)";
    case ESP_RST_BROWNOUT: return "BROWNOUT (queda de tensão!)";
    case ESP_RST_WDT: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: return "watchdog";
    case ESP_RST_EXT: return "reset externo";
    default: return "outro";
  }
}

// ---------------------------------------------------------------------------
// Diagnóstico do touch: descobre se a tela é capacitiva (GT911 no I2C 33/32) ou
// resistiva (XPT2046, cuja linha IRQ no GPIO36 vai a 0 quando a tela é pressionada).
// Envia "#TOUCH,I2C,<endereços>|NENHUM,IRQ36=<n>" a cada 5 s e "#IRQ36,0" ao pressionar.
// ---------------------------------------------------------------------------
#if defined(ARDUINO_ARCH_ESP32) && USE_TOUCH
#include <Wire.h>
static char touchProbe[80] = "";
static void probeTouch() {
  // reset do GT911 com INT baixo -> endereço 0x5D
  pinMode(21, OUTPUT);
  digitalWrite(21, LOW);
  pinMode(25, OUTPUT);
  digitalWrite(25, LOW);
  delay(10);
  digitalWrite(25, HIGH);
  delay(60);
  pinMode(21, INPUT);
  delay(50);
  Wire.begin(33, 32, 100000);
  size_t n = snprintf(touchProbe, sizeof touchProbe, "#TOUCH,I2C");
  int achados = 0;
  for (uint8_t a = 0x08; a < 0x78 && n < sizeof touchProbe - 8; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      n += snprintf(touchProbe + n, sizeof touchProbe - n, ",%02X", a);
      achados++;
    }
  }
  if (!achados) n += snprintf(touchProbe + n, sizeof touchProbe - n, ",NENHUM");
  Wire.end();
  pinMode(36, INPUT);
}
static void reportTouchProbe() {
  static uint32_t ultimo = 0;
  static int irqAntes = 1;
  const int irq = digitalRead(36);
  if (irq == 0 && irqAntes == 1) echo("#IRQ36,0\n");
  irqAntes = irq;
  if (millis() - ultimo >= 5000) {
    ultimo = millis();
    echo("%s,IRQ36=%d\n", touchProbe, irq);
  }
}
#else
static void probeTouch() {}
static void reportTouchProbe() {}
#endif

static void announceReady() {
  say("\nPronto! Aproxime uma tag da antena do módulo.\n");
  echo("#READY,%lu,%d\n", (unsigned long)currentBaud, powerDbm);
  ledWrite(false, false, false);
  if (startInMulti && !multiMode) {
    multiMode = true;
    startMulti();
    say("modo contínuo (multi-poll) ligado\n");
  }
#if RFID_EXPERIMENTO
  expInicio();
#endif
}

#if RFID_EXPERIMENTO
#include "experimento_alcance.h"
#endif

void setup() {
#if !RFID_ON_UART0
  Serial.begin(115200);
  delay(300);
#endif
  probeTouch();  // antes do uiInit (que inicializa o touch da LovyanGFX)
  uiInit();
  say("=== SmartCart | teste RFID: ESP32 + YRM100 ===\n");
  say("Ligação: %s (RX=GPIO%d, TX=GPIO%d)\n", RFID_ON_UART0 ? "UART0/P1 - USB ocupado" : "UART2", RFID_RX_PIN,
      RFID_TX_PIN);
  const esp_reset_reason_t rr = esp_reset_reason();
  say("Motivo do último reset: %s\n", resetReasonText(rr));
  if (rr == ESP_RST_BROWNOUT)
    say("  -> queda de tensão: reforce a alimentação (capacitor maior, cabo/fonte melhor).\n");

#if USE_RGB_LED
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);
  ledWrite(false, false, true);  // azul = inicializando
#endif
#if RFID_EN_PIN >= 0
  pinMode(RFID_EN_PIN, OUTPUT);
  digitalWrite(RFID_EN_PIN, LOW);
  delay(50);
  digitalWrite(RFID_EN_PIN, HIGH);  // liga o módulo
#endif
  delay(700);  // o módulo carrega o firmware interno ao ligar

  if (connectModule(true)) {
    configureModule();
    announceReady();
  } else {
    ledWrite(true, false, false);  // vermelho = falha
    say("Vou continuar tentando a cada 5 s. Corrija a ligação; não precisa reiniciar.\n");
  }
  uiTick(true);
}

void loop() {
  static uint32_t lastStatus = 0, lastRetry = 0, lastSilentWarn = 0;
#if !RFID_ON_UART0
  handleUsb();
#endif
  pumpRx();

  if (ledOffAt && (int32_t)(millis() - ledOffAt) >= 0) {
    ledWrite(false, false, false);
    ledOffAt = 0;
  }

  if (!moduleOk) {
    if (millis() - lastRetry > 5000) {
      lastRetry = millis();
      if (connectModule(true)) {
        configureModule();
        announceReady();
      } else {
        ledWrite(true, false, false);
      }
    }
    uiTick();
    return;
  }

  doPolling();
  checkAbsent();
  pollTouch();
#if RFID_EXPERIMENTO
  expTick();
#else
  reportTouchProbe();
#endif
  for (int i = 0; i < carrinho::MAX_TAGS; i++) {  // remoções automáticas (um evento por chamada)
    const carrinho::Evento ev = cart.tick(millis());
    if (ev.tipo == carrinho::EV_NADA) break;
    onCartEvent(ev);
  }

  // aviso se o módulo parar de responder
  if (millis() - lastFrameMs > 3000 && millis() - lastSilentWarn > 5000 && (pollsSent || multiMode)) {
    lastSilentWarn = millis();
    say("(!) Nenhuma resposta do módulo há 3 s. Cabo solto? Queda de tensão?\n");
  }

  if (millis() - lastStatus > STATUS_EVERY_MS) {
    lastStatus = millis();
    bool any = false;
    for (auto& e : tags)
      if (e.used && e.present) any = true;
    if (any) listTags();
  }
  uiTick();
}
