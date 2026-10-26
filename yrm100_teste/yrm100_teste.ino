/*
  SmartCart - Teste de leitura RFID: ESP32-3248S035C + módulo YRM100 (UART) + LCD

  O que este sketch faz:
    1. Abre a UART do ESP32 nos pinos RFID_RX_PIN / RFID_TX_PIN
    2. Fala com o módulo: detecta o baud, lê versão/fabricante, desliga o "sleep",
       ajusta região e potência de RF
    3. Faz inventário contínuo e mostra as tags NA TELA (e no Serial Monitor, se disponível):
         [+] tag nova entrou     [-] tag sumiu (não vista por ABSENT_MS)
    4. Pisca o LED RGB da placa em verde a cada tag nova (opcional)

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
#define RFID_POWER_DBM 20   // 15..26. Comece com 20; suba se não ler, desça se ler "demais"
#endif
#define ABSENT_MS 1500      // tag sem ser vista por este tempo => considerada removida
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
// ============================================================================

#define RFID_ON_UART0 ((RFID_RX_PIN) == 3 && (RFID_TX_PIN) == 1)
#if RFID_ON_UART0
#define RFID Serial   // UART0: mesma UART do USB. NUNCA usar Serial.print neste modo!
#else
#define RFID Serial2
#endif

#include "lcd_ui.h"

static const uint32_t BAUD_CANDIDATES[] = {115200, 9600, 57600, 38400, 19200};

static yrm100::Parser parser;
static uint32_t currentBaud = RFID_BAUD;

// ---- estado do módulo ----
static bool moduleOk = false;
static bool searching = false;
static bool multiMode = false;
static bool verbose = false;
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
#define MAX_TAGS 24
static TagEntry tags[MAX_TAGS];

// ---- LED ----
static uint32_t ledOffAt = 0;

// ---- controle de polling ----
static bool pollOutstanding = false;
static uint32_t lastPollMs = 0;

// ================================ saída/log ==================================
// say(): USB (se livre) + log da tela.   usb(): só USB (detalhes; some no modo UART0).
static void (*sayHook)(const char*) = nullptr;  // gancho usado só pelo simulador de testes

static void emitUsb(const char* s) {
#if !RFID_ON_UART0
  Serial.print(s);
#else
  (void)s;
#endif
}

static void uiTick(bool force = false);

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

// ================================== tela =====================================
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
  bool taken[MAX_TAGS] = {false};
  for (auto& e : tags)
    if (e.used && e.present) s.present++;
  // mostra as tags presentes na ordem de chegada (ordem estável, sem "pular" linhas)
  while (s.shown < UI_MAX_ROWS) {
    int best = -1;
    for (int i = 0; i < MAX_TAGS; i++) {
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
  UiState s;
  buildUi(s);
  uiRender(s);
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
  if (isNew || reappeared) {
    say("[+] TAG %s  RSSI %d dBm\n", epc, t.rssi);
    usb("    PC %04X  CRC %04X\n", t.pc, t.crc);
    ledFlashGreen();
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
enum ProbeResult { PROBE_OK, PROBE_NO_BYTES, PROBE_GARBAGE };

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
  if (getPower(p)) say("  potência lida de volta: %.2f dBm\n", p);
}

// ============================ polling de tags ===============================
static void startMulti() {
  const uint8_t pl[3] = {0x22, 0xFF, 0xFF};  // 65535 inventários seguidos
  sendCmd(yrm100::CMD_MULTI_POLL, pl, 3);
  lastPollMs = millis();
  lastFrameMs = millis();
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
      say("[-] TAG %s  saiu\n", epc);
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

static void announceReady() {
  say("\nPronto! Aproxime uma tag da antena do módulo.\n");
  ledWrite(false, false, false);
}

void setup() {
#if !RFID_ON_UART0
  Serial.begin(115200);
  delay(300);
#endif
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
