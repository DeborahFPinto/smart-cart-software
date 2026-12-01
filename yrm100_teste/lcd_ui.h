// lcd_ui.h
// Tela de teste para o ESP32-3248S035C (ST7796 320x480, SPI) usando a biblioteca LovyanGFX.
// A configuração do hardware está AQUI DENTRO (não precisa editar arquivos da biblioteca).
//
// Pinos do display nesta placa (fonte: definições da placa Sunton ESP32-3248S035C):
//   SCLK=14  MOSI=13  CS=15  DC=2  RST=(ligado ao EN do ESP32)  BL=27
// Toque capacitivo GT911 (I2C): SDA=33  SCL=32  INT=21  RST=25  (endereço 0x5D ou 0x14; a biblioteca testa os dois)
//   Ainda não confirmado no hardware: se o toque sair girado/espelhado, ajuste TOUCH_OFFSET_ROTATION (0..7).
// Se USE_LCD = 0 todas as funções viram "nada" e a biblioteca não é necessária.
#pragma once

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#ifndef USE_LCD
#define USE_LCD 1
#endif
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
#define LCD_BRIGHTNESS 200
#endif
#ifndef USE_TOUCH
#define USE_TOUCH 1
#endif
#ifndef TOUCH_OFFSET_ROTATION
#define TOUCH_OFFSET_ROTATION 0
#endif

#define UI_MAX_ROWS 4  // tags exibidas na lista

struct UiRow {
  char epc[128];      // texto da esquerda (EPC ou nome do produto)
  int rssi;
  char right[20] = "";  // se não vazio, aparece à direita NO LUGAR da barra de RSSI (ex.: preço)
};

struct UiState {
  bool moduleOk = false;
  bool searching = false;
  bool multi = false;
  uint32_t baud = 0;
  int powerDbm = 0;
  int present = 0;  // tags presentes agora
  int shown = 0;    // quantas entram em rows[]
  UiRow rows[UI_MAX_ROWS];
  uint32_t totalReads = 0;
  char lastEpc[128] = {0};
  int lastRssi = 0;
  const char* hint = "";
  // Se line1 != nullptr (e o módulo estiver ok), o resumo usa estas linhas em vez do texto padrão.
  // tom: 0 apagado, 1 verde, 2 amarelo, 3 vermelho, 4 branco
  const char* line1 = nullptr;
  const char* line2 = nullptr;
  int tone1 = 0, tone2 = 0;
};

#if USE_LCD

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
#if USE_TOUCH
  lgfx::Touch_GT911 _touch;
#endif

 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 13;
      cfg.pin_miso = -1;  // não lemos o display (GPIO12 é pino de boot; melhor não usar)
      cfg.pin_dc = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 15;
      cfg.pin_rst = -1;  // o reset do display é o próprio EN do ESP32
      cfg.pin_busy = -1;
      cfg.panel_width = 320;
      cfg.panel_height = 480;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert = (LCD_INVERT != 0);
      cfg.rgb_order = (LCD_RGB_ORDER != 0);
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl = 27;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
#if USE_TOUCH
    {
      auto cfg = _touch.config();
      cfg.i2c_port = 1;
      cfg.pin_sda = 33;
      cfg.pin_scl = 32;
      cfg.pin_int = -1;  // GPIO21 é o INT do GT911, mas a LovyanGFX só lê quando ele está em 0 e o nível ativo
                         // depende da config do chip -> lê sempre pelo I2C (pollTouch limita a ~50 Hz)
      cfg.pin_rst = 25;
      cfg.i2c_addr = 0x5D;
      cfg.freq = 400000;
      cfg.x_min = 0;
      cfg.x_max = 319;
      cfg.y_min = 0;
      cfg.y_max = 479;
      cfg.offset_rotation = TOUCH_OFFSET_ROTATION;
      cfg.bus_shared = false;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
#endif
    setPanel(&_panel);
  }
};

static LGFX tft;

// ------------------------------ cores / fontes ------------------------------
static constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static const uint16_t C_BG = rgb565(12, 16, 24);
static const uint16_t C_BAR = rgb565(28, 36, 56);
static const uint16_t C_LINE = rgb565(40, 48, 66);
static const uint16_t C_TEXT = rgb565(230, 235, 245);
static const uint16_t C_DIM = rgb565(130, 140, 160);
static const uint16_t C_OK = rgb565(60, 220, 110);
static const uint16_t C_WARN = rgb565(255, 190, 50);
static const uint16_t C_BAD = rgb565(255, 80, 80);

#define F_SMALL (&lgfx::fonts::Font2)  // 16 px
#define F_BIG (&lgfx::fonts::Font4)    // 26 px

static const int BAR_H = 32;
static const int SUM_Y1 = 38;   // linha 1 do resumo
static const int SUM_Y2 = 80;   // linha 2 do resumo
static const int ROW_Y0 = 104;  // início da lista
static const int ROW_H = 32;
static const int LOG_Y0 = ROW_Y0 + UI_MAX_ROWS * ROW_H + 4;
static const int LOG_H = 16;
static const int LOG_LINES = 5;
static const int LOG_CHARS = 50;  // cabe em 480 px com a Font2 (estimativa conservadora)

// ------------------------ cache: só redesenha o que mudou --------------------
static const int N_CELLS = 4 + UI_MAX_ROWS * 2 + LOG_LINES;
static char cellKey[N_CELLS][96];
static bool cellChanged(int id, const char* key) {
  if (strncmp(cellKey[id], key, sizeof cellKey[id]) == 0) return false;
  strncpy(cellKey[id], key, sizeof cellKey[id] - 1);
  cellKey[id][sizeof cellKey[id] - 1] = '\0';
  return true;
}
enum { CELL_STATUS = 0, CELL_SUM1, CELL_SUM2, CELL_RESERVED, CELL_ROW0, CELL_LOG0 = CELL_ROW0 + UI_MAX_ROWS * 2 };

static void text(int x, int y, const char* s, uint16_t fg, uint16_t bg, const lgfx::IFont* font, float size = 1.0f) {
  tft.setFont(font);
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.drawString(s, x, y);
}

static void textRight(int xr, int y, const char* s, uint16_t fg, uint16_t bg, const lgfx::IFont* font, float size = 1.0f) {
  tft.setFont(font);
  tft.setTextSize(size);
  const int w = tft.textWidth(s);
  tft.setTextColor(fg, bg);
  tft.drawString(s, xr - w, y);
}

// ------------------------- log rolante (ASCII, sem acentos) ------------------
static char logLines[LOG_LINES][LOG_CHARS + 1];
static int logCount = 0;

// Converte UTF-8 para ASCII (as fontes embutidas não têm acentos).
static void foldAscii(const char* in, char* out, size_t cap) {
  size_t o = 0;
  for (size_t i = 0; in[i] && o + 1 < cap;) {
    const uint8_t c = (uint8_t)in[i];
    if (c < 0x80) {
      out[o++] = (char)c;
      i++;
    } else if (c == 0xC3 && in[i + 1]) {
      const uint8_t d = (uint8_t)in[i + 1];
      char r = '?';
      switch (d) {
        case 0xA0: case 0xA1: case 0xA2: case 0xA3: r = 'a'; break;
        case 0xA9: case 0xAA: r = 'e'; break;
        case 0xAD: r = 'i'; break;
        case 0xB3: case 0xB4: case 0xB5: r = 'o'; break;
        case 0xBA: r = 'u'; break;
        case 0xA7: r = 'c'; break;
        case 0x80: case 0x81: case 0x82: case 0x83: r = 'A'; break;
        case 0x89: case 0x8A: r = 'E'; break;
        case 0x8D: r = 'I'; break;
        case 0x93: case 0x94: case 0x95: r = 'O'; break;
        case 0x9A: r = 'U'; break;
        case 0x87: r = 'C'; break;
      }
      out[o++] = r;
      i += 2;
    } else {  // outro caractere multibyte: pula a sequência inteira
      size_t n = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
      i += n;
      out[o++] = '-';
    }
  }
  out[o] = '\0';
}

void uiLog(const char* msg) {
  char folded[320];
  foldAscii(msg, folded, sizeof folded);
  char* p = folded;
  while (*p) {
    char* nl = strchr(p, '\n');
    if (nl) *nl = '\0';
    while (*p == ' ') p++;  // tira recuo
    if (*p) {
      if (logCount == LOG_LINES) {
        for (int i = 1; i < LOG_LINES; i++) strcpy(logLines[i - 1], logLines[i]);
        logCount--;
      }
      strncpy(logLines[logCount], p, LOG_CHARS);
      logLines[logCount][LOG_CHARS] = '\0';
      logCount++;
    }
    if (!nl) break;
    p = nl + 1;
  }
}

// -------------------------------- inicialização -----------------------------
// Redesenha o fundo da tela de diagnóstico e invalida o cache (ao entrar nela vindo de outra tela).
// comVoltar = o usuário abriu o diagnóstico pelo carrinho (toque no topo volta).
void uiDiagReset(bool comVoltar) {
  tft.fillScreen(C_BG);
  memset(cellKey, 0, sizeof cellKey);
  tft.fillRect(0, 0, tft.width(), BAR_H, C_BAR);
  text(8, 3, comVoltar ? "< Voltar" : "SmartCart RFID", C_TEXT, C_BAR, F_BIG);
  tft.drawFastHLine(0, BAR_H, tft.width(), C_LINE);
  tft.drawFastHLine(0, LOG_Y0 - 3, tft.width(), C_LINE);
}

void uiInit() {
  tft.init();
  tft.setRotation(LCD_ROTATION);
  tft.setBrightness(LCD_BRIGHTNESS);
  uiDiagReset(false);
}

// true enquanto há um dedo na tela; x/y já na orientação da tela.
bool uiGetTouch(int& x, int& y) {
#if USE_TOUCH
  int32_t tx = 0, ty = 0;
  if (!tft.getTouch(&tx, &ty)) return false;
  x = (int)tx;
  y = (int)ty;
  return true;
#else
  (void)x; (void)y;
  return false;
#endif
}

// ---------------------------------- desenho ---------------------------------
static uint16_t rssiColor(int rssi) { return rssi >= -55 ? C_OK : (rssi >= -70 ? C_WARN : rgb565(255, 140, 60)); }

static void shortEpc(const char* epc, char* out, size_t cap) {
  // até 24 caracteres (EPC de 96 bits); mais longo -> corta com "..."
  if (strlen(epc) <= 24) {
    snprintf(out, cap, "%s", epc);
  } else {
    snprintf(out, cap, "%.21s...", epc);
  }
}

void uiRender(const UiState& s) {
  const int W = tft.width();
  char k[192], b[128], e[64];

  // ---- barra superior: estado do módulo ----
  if (s.searching) {
    snprintf(b, sizeof b, "PROCURANDO MODULO...");
    snprintf(k, sizeof k, "S|%s", b);
  } else if (s.moduleOk) {
    snprintf(b, sizeof b, "OK %lubd %ddBm %s", (unsigned long)s.baud, s.powerDbm, s.multi ? "CONTINUO" : "SIMPLES");
    snprintf(k, sizeof k, "O|%s", b);
  } else {
    snprintf(b, sizeof b, "MODULO SEM RESPOSTA");
    snprintf(k, sizeof k, "B|%s", b);
  }
  if (cellChanged(CELL_STATUS, k)) {
    tft.fillRect(212, 1, W - 212, BAR_H - 1, C_BAR);
    textRight(W - 8, 8, b, s.searching ? C_WARN : (s.moduleOk ? C_OK : C_BAD), C_BAR, F_SMALL);
  }

  // ---- resumo (2 linhas) ----
  char l1[96], l2[128];
  uint16_t c1 = C_DIM, c2 = C_DIM;
  if (s.searching) {
    snprintf(l1, sizeof l1, "Procurando o modulo...");
    c1 = C_WARN;
    snprintf(l2, sizeof l2, "aguarde, testando baud rates");
  } else if (!s.moduleOk) {
    snprintf(l1, sizeof l1, "MODULO NAO RESPONDE");
    c1 = C_BAD;
    snprintf(l2, sizeof l2, "%.48s", s.hint);
    c2 = C_WARN;
  } else if (s.line1) {
    const uint16_t tons[] = {C_DIM, C_OK, C_WARN, C_BAD, C_TEXT};
    snprintf(l1, sizeof l1, "%s", s.line1);
    snprintf(l2, sizeof l2, "%s", s.line2 ? s.line2 : "");
    c1 = tons[(unsigned)s.tone1 % 5];
    c2 = tons[(unsigned)s.tone2 % 5];
  } else if (s.present > 0) {
    snprintf(l1, sizeof l1, s.present == 1 ? "1 tag detectada" : "%d tags detectadas", s.present);
    c1 = C_OK;
    shortEpc(s.lastEpc, e, sizeof e);
    snprintf(l2, sizeof l2, "ultima: %s  %d dBm", e, s.lastRssi);
    c2 = C_TEXT;
  } else {
    snprintf(l1, sizeof l1, "Aproxime uma tag");
    snprintf(l2, sizeof l2, "leituras: %lu", (unsigned long)s.totalReads);
  }
  if (s.present > UI_MAX_ROWS) {
    const size_t n = strlen(l2);
    snprintf(l2 + n, sizeof l2 - n, "  (+%d)", s.present - UI_MAX_ROWS);
  }
  snprintf(k, sizeof k, "%s|%u", l1, (unsigned)c1);
  if (cellChanged(CELL_SUM1, k)) {
    tft.fillRect(0, SUM_Y1, W, 40, C_BG);
    text(8, SUM_Y1 + 2, l1, c1, C_BG, F_BIG, 1.3f);
  }
  snprintf(k, sizeof k, "%s|%u", l2, (unsigned)c2);
  if (cellChanged(CELL_SUM2, k)) {
    tft.fillRect(0, SUM_Y2, W, 22, C_BG);
    text(8, SUM_Y2 + 3, l2, c2, C_BG, F_SMALL);
  }

  // ---- lista de tags ----
  for (int i = 0; i < UI_MAX_ROWS; i++) {
    const int y = ROW_Y0 + i * ROW_H;
    const bool has = i < s.shown;
    if (has) shortEpc(s.rows[i].epc, e, sizeof e);
    // EPC
    snprintf(k, sizeof k, "%s", has ? e : "");
    if (cellChanged(CELL_ROW0 + i * 2, k)) {
      tft.fillRect(0, y, 300, ROW_H, C_BG);
      if (has) {
        text(8, y + 6, e, C_TEXT, C_BG, F_SMALL, 1.25f);
        tft.drawFastHLine(0, y + ROW_H - 1, W, C_LINE);
      }
    }
    // RSSI + barra (ou texto à direita, ex.: preço)
    if (has && s.rows[i].right[0]) {
      snprintf(k, sizeof k, "T|%s", s.rows[i].right);
    } else {
      snprintf(k, sizeof k, has ? "%d" : "-", has ? s.rows[i].rssi : 0);
    }
    if (cellChanged(CELL_ROW0 + i * 2 + 1, k)) {
      tft.fillRect(300, y, W - 300, ROW_H, C_BG);
      if (has && s.rows[i].right[0]) {
        textRight(W - 8, y + 6, s.rows[i].right, C_TEXT, C_BG, F_SMALL, 1.25f);
        tft.drawFastHLine(300, y + ROW_H - 1, W - 300, C_LINE);
      } else if (has) {
        const int rssi = s.rows[i].rssi;
        char r[24];
        snprintf(r, sizeof r, "%d dBm", rssi);
        text(304, y + 6, r, rssiColor(rssi), C_BG, F_SMALL, 1.25f);
        int pct = (rssi + 85) * 100 / 50;  // -85 dBm = 0%, -35 dBm = 100%
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        const int bw = 62;
        tft.drawRect(W - bw - 8, y + 9, bw, 14, C_DIM);
        tft.fillRect(W - bw - 7, y + 10, (bw - 2) * pct / 100, 12, rssiColor(rssi));
        tft.drawFastHLine(300, y + ROW_H - 1, W - 300, C_LINE);
      }
    }
  }

  // ---- log (últimas linhas) ----
  for (int i = 0; i < LOG_LINES; i++) {
    const char* line = i < logCount ? logLines[i] : "";
    if (!cellChanged(CELL_LOG0 + i, line)) continue;
    const int y = LOG_Y0 + i * LOG_H;
    tft.fillRect(0, y, W, LOG_H, C_BG);
    uint16_t c = C_DIM;
    if (!strncmp(line, "[+]", 3)) c = C_OK;
    else if (!strncmp(line, "[-]", 3)) c = C_WARN;
    else if (!strncmp(line, "***", 3) || !strncmp(line, "(!)", 3)) c = C_BAD;
    text(6, y, line, c, C_BG, F_SMALL);
  }
}

#else  // USE_LCD == 0 -------------------------------------------------------

void uiInit() {}
void uiDiagReset(bool) {}
void uiLog(const char*) {}
void uiRender(const UiState&) {}
bool uiGetTouch(int&, int&) { return false; }

#endif
