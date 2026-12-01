// Mini-shim de Arduino/ESP32 para rodar o sketch no PC contra um YRM100 SIMULADO.
// Só existe para testar a lógica do .ino sem hardware; não vai para o ESP32.
#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "yrm100_proto.h"

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define SERIAL_8N1 0x800001c
// Deslocamento aplicado ao RSSI dos cenários (o carrinho não usa mais RSSI; só aparece nos ecos #R/#TAG+/#ADD).
#define SIM_RSSI_OFFSET (-2)

// ------------------------------- tempo virtual ------------------------------
inline uint32_t g_now = 0;
inline std::string g_out;  // tudo que o sketch imprimiu no Serial USB
inline int g_ledWrites = 0;

inline uint32_t millis() { return g_now; }
void sim_tick();  // definido abaixo
inline void delay(uint32_t ms) {
  for (uint32_t i = 0; i < ms; i++) {
    g_now++;
    sim_tick();
  }
}
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) { g_ledWrites++; }
// Botão BOOT (GPIO0) simulado: g_btnPressedUntil > g_now => apertado (nível baixo)
inline uint32_t g_btnPressedUntil = 0;
inline int digitalRead(int pin) { return (pin == 0 && g_now < g_btnPressedUntil) ? LOW : HIGH; }

// ---------------------------------- String ----------------------------------
class String {
 public:
  String() {}
  String(const char* s) : s_(s) {}
  String(const std::string& s) : s_(s) {}
  String& operator=(const char* s) { s_ = s; return *this; }
  String& operator+=(char c) { s_ += c; return *this; }
  size_t length() const { return s_.size(); }
  char charAt(size_t i) const { return i < s_.size() ? s_[i] : 0; }
  void trim() {
    size_t a = s_.find_first_not_of(" \t\r\n");
    size_t b = s_.find_last_not_of(" \t\r\n");
    s_ = (a == std::string::npos) ? "" : s_.substr(a, b - a + 1);
  }
  String substring(size_t from) const { return String(from < s_.size() ? s_.substr(from) : ""); }
  long toInt() const { return atol(s_.c_str()); }
  const char* c_str() const { return s_.c_str(); }

 private:
  std::string s_;
};

// ----------------------------- YRM100 simulado ------------------------------
struct SimTag {
  std::vector<uint8_t> epc;
  int8_t rssi;  // RSSI que a tag teria com o módulo a 15 dBm (ver simInventory)
  uint32_t from, to;  // presente no campo entre [from, to) ms
};

struct SimModule {
  bool garbage = false;       // devolve lixo em vez de frames
  uint32_t baud = 115200;     // baud em que o módulo fala
  uint32_t poweredAt = 0;     // ms em que o módulo é ligado (0 = já ligado)
  bool neverPowered = false;
  std::vector<SimTag> field;
  int powerCentiDbm = 2600;
  int region = 0;
  int idleMinutes = 99;
  bool multi = false;
  uint32_t nextMulti = 0;
  uint32_t polls = 0;
  std::deque<std::pair<uint32_t, uint8_t>> out;  // (instante de liberação, byte)
  yrm100::Parser rxParser;
  std::deque<std::pair<uint32_t, std::string>> usbScript;  // (instante, linha digitada)
  std::deque<uint32_t> buttonScript;                        // instantes em que o BOOT é apertado (150 ms)
};
inline SimModule sim;

inline bool simPowered() { return !sim.neverPowered && g_now >= sim.poweredAt; }

inline void simPush(uint32_t delayMs, uint8_t type, uint8_t cmd, const std::vector<uint8_t>& pl) {
  std::vector<uint8_t> f = {yrm100::HEADER, type, cmd, (uint8_t)(pl.size() >> 8), (uint8_t)(pl.size() & 0xFF)};
  f.insert(f.end(), pl.begin(), pl.end());
  f.push_back(yrm100::checksum(f.data() + 1, f.size() - 1));
  f.push_back(yrm100::END);
  for (uint8_t b : f) sim.out.push_back({g_now + delayMs, b});
}

inline void simInventory(uint32_t delayMs) {
  bool any = false;
  for (auto& t : sim.field) {
    if (g_now >= t.from && g_now < t.to) {
      // RSSI do cenário = valor a 15 dBm; o recebido sobe 1 dB por dB de potência a mais
      const int rssi = t.rssi + SIM_RSSI_OFFSET;
      std::vector<uint8_t> pl = {(uint8_t)(int8_t)rssi, 0x34, 0x00};
      pl.insert(pl.end(), t.epc.begin(), t.epc.end());
      pl.push_back(0x16);
      pl.push_back(0x3D);
      simPush(delayMs, yrm100::TYPE_NOTICE, yrm100::CMD_SINGLE_POLL, pl);
      any = true;
    }
  }
  if (!any) simPush(delayMs, yrm100::TYPE_RESPONSE, yrm100::CMD_ERROR, {yrm100::ERR_NO_TAG});
}

inline void simHandleCommand(const yrm100::Frame& f) {
  using namespace yrm100;
  switch (f.cmd) {
    case CMD_INFO: {
      std::string s = f.payload[0] == 0 ? "M100 26dBm V1.0" : f.payload[0] == 1 ? "FW: V2.3.5" : "MagicRF";
      std::vector<uint8_t> pl = {f.payload[0]};
      pl.insert(pl.end(), s.begin(), s.end());
      simPush(8, TYPE_RESPONSE, CMD_INFO, pl);
      break;
    }
    case CMD_SET_IDLE:
      sim.idleMinutes = f.payload[0];
      simPush(8, TYPE_RESPONSE, CMD_SET_IDLE, {f.payload[0]});
      break;
    case CMD_SET_REGION:
      sim.region = f.payload[0];
      simPush(8, TYPE_RESPONSE, CMD_SET_REGION, {0x00});
      break;
    case CMD_SET_POWER:
      sim.powerCentiDbm = (f.payload[0] << 8) | f.payload[1];
      simPush(8, TYPE_RESPONSE, CMD_SET_POWER, {0x00});
      break;
    case CMD_GET_POWER:
      simPush(8, TYPE_RESPONSE, CMD_GET_POWER, {(uint8_t)(sim.powerCentiDbm >> 8), (uint8_t)(sim.powerCentiDbm & 0xFF)});
      break;
    case CMD_SINGLE_POLL:
      sim.polls++;
      simInventory(30);
      break;
    case CMD_MULTI_POLL:
      sim.multi = true;
      sim.nextMulti = g_now + 30;
      break;
    case CMD_STOP_POLL:
      sim.multi = false;
      simPush(5, TYPE_RESPONSE, CMD_STOP_POLL, {0x00});
      break;
    default:
      simPush(5, TYPE_RESPONSE, CMD_ERROR, {0x17});
  }
}

inline int g_serialPrints = 0;  // chamadas de print/printf no objeto Serial (USB)
inline std::string g_linkTx;    // bytes enviados pelo ESP na UART do módulo (no modo UART0 o PC também vê)

// Uma só classe para Serial (UART0/USB) e Serial2. begin(baud) = uso como USB;
// begin(baud, cfg, rx, tx) = ligada ao módulo simulado.
struct HardwareSerial {
  uint32_t hostBaud = 0;
  bool linkMode = false;
  std::deque<char> in;  // bytes digitados no Serial Monitor
  bool isSerial0 = false;

  void begin(unsigned long) {}
  void begin(uint32_t baud, uint32_t, int, int) { hostBaud = baud; linkMode = true; }
  void end() { hostBaud = 0; linkMode = false; }
  void setRxBufferSize(size_t) {}
  bool linkOk() { return linkMode && simPowered() && hostBaud == sim.baud; }

  int available() {
    if (!linkMode) return (int)in.size();
    int n = 0;
    for (auto& e : sim.out)
      if (e.first <= g_now) n++;
      else break;
    return n;
  }
  int read() {
    if (!linkMode) { char c = in.front(); in.pop_front(); return c; }
    uint8_t b = sim.out.front().second;
    sim.out.pop_front();
    return b;
  }
  size_t write(uint8_t b) { return write(&b, 1); }
  size_t write(const uint8_t* p, size_t n) {
    if (linkMode) g_linkTx.append((const char*)p, n);  // tudo que sai na linha TX do módulo
    if (!linkOk()) return n;  // fios soltos / baud errado: o módulo não entende nada
    for (size_t i = 0; i < n; i++)
      if (sim.rxParser.feed(p[i])) simHandleCommand(sim.rxParser.frame());
    return n;
  }
  void flush() {}

  // --- saída "USB": no simulador só contamos; o texto real chega por sayHook ---
  size_t print(const char* s) { g_serialPrints++; return strlen(s); }
  void printf(const char*, ...) { g_serialPrints++; }
  void println(const char* = "") { g_serialPrints++; }
};
inline HardwareSerial Serial;
inline HardwareSerial Serial2;

inline void sim_tick() {
  // lixo na linha (modo "garbage"): bytes aleatórios que nunca formam frame válido
  if (sim.garbage && simPowered() && g_now % 7 == 0) sim.out.push_back({g_now, (uint8_t)(0x40 + (g_now % 13))});
  // multi-poll: inventários contínuos
  if (sim.multi && simPowered() && g_now >= sim.nextMulti) {
    simInventory(0);
    sim.nextMulti = g_now + 40;
  }
  // botão BOOT
  while (!sim.buttonScript.empty() && sim.buttonScript.front() <= g_now) {
    g_btnPressedUntil = g_now + 150;
    sim.buttonScript.pop_front();
  }
  // script de comandos digitados no Serial Monitor
  while (!sim.usbScript.empty() && sim.usbScript.front().first <= g_now) {
    for (char c : sim.usbScript.front().second) Serial.in.push_back(c);
    Serial.in.push_back('\n');
    sim.usbScript.pop_front();
  }
}
