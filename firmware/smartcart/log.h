// SmartCart - saída de texto: tela (say), USB (usb), linhas para o PC (echo/LOG) e LED.
// Ligação UART0: o USB é o mesmo fio do módulo, então NADA de Serial.print. Para depurar, use LOG(MODULO, ...),
// que vira uma linha "#LOG,MODULO,texto" (ASCII) que o módulo ignora e o tools/monitor_carrinho.py mostra.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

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

// Log de depuração: LOG(REDE, "conectado ip=%s", ip) -> "#LOG,REDE,conectado ip=..." (uma linha, sem acento).
// Cada módulo liga/desliga em config.h (LOG_RFID, LOG_REDE...). Desligado, o compilador remove a chamada.
static void logLinha(const char* modulo, const char* fmt, ...) {
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  for (char* p = buf; *p; p++)
    if (*p == '\n' || *p == '\r') *p = ' ';  // sempre uma linha só
  echo("#LOG,%s,%s\n", modulo, buf);
}
#define LOG(modulo, ...)                                     \
  do {                                                       \
    if (LOG_##modulo) logLinha(#modulo, __VA_ARGS__);        \
  } while (0)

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
