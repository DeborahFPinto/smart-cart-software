// Shim MÍNIMO da LovyanGFX para rodar lcd_ui.h no PC.
// NÃO é a biblioteca real: serve para (1) compilar o código de tela, (2) gravar as operações
// de desenho e (3) gerar uma imagem de pré-visualização aproximada (render_preview.py).
// Os nomes de campos/métodos foram escritos a partir do uso documentado da LovyanGFX v1; a
// compatibilidade com a biblioteca real só se confirma compilando na Arduino IDE.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#define SPI2_HOST 1
#define SPI_DMA_CH_AUTO 3

namespace lgfx {

struct IFont {
  const char* name;
  int charW, charH;  // estimativa de largura média / altura
};
using GFXfont = IFont;
namespace fonts {
inline IFont Font2{"Font2", 9, 16};
inline IFont Font4{"Font4", 14, 26};
// FreeSans (Adafruit GFX): larguras médias estimadas a partir do xAdvance dos dígitos/minúsculas
inline IFont FreeSans9pt7b{"FreeSans9", 10, 17};
inline IFont FreeSans12pt7b{"FreeSans12", 13, 23};
inline IFont FreeSans18pt7b{"FreeSans18", 19, 34};
inline IFont FreeSans24pt7b{"FreeSans24", 25, 46};
inline IFont FreeSansBold9pt7b{"FreeSansBold9", 11, 17};
inline IFont FreeSansBold12pt7b{"FreeSansBold12", 14, 23};
inline IFont FreeSansBold18pt7b{"FreeSansBold18", 20, 34};
inline IFont FreeSansBold24pt7b{"FreeSansBold24", 26, 46};
}  // namespace fonts

struct Bus_SPI {
  struct config_t {
    int spi_host = 0, spi_mode = 0;
    uint32_t freq_write = 0, freq_read = 0;
    bool spi_3wire = false, use_lock = false;
    int dma_channel = 0;
    int pin_sclk = -1, pin_mosi = -1, pin_miso = -1, pin_dc = -1;
  };
  config_t config() { return c_; }
  void config(const config_t& c) { c_ = c; }
  config_t c_;
};

struct Light_PWM {
  struct config_t {
    int pin_bl = -1;
    bool invert = false;
    uint32_t freq = 0;
    int pwm_channel = 0;
  };
  config_t config() { return c_; }
  void config(const config_t& c) { c_ = c; }
  config_t c_;
};

struct Touch_GT911 {
  struct config_t {
    uint32_t freq = 0;
    int x_min = 0, x_max = 0, y_min = 0, y_max = 0;
    bool bus_shared = true;
    int pin_int = -1, pin_rst = -1, offset_rotation = 0;
    int i2c_port = 0, pin_scl = -1, pin_sda = -1, i2c_addr = 0;
  };
  config_t config() { return c_; }
  void config(const config_t& c) { c_ = c; }
  bool init() { return true; }
  config_t c_;
};

// toque simulado (o simulador escreve aqui)
inline bool g_touchDown = false;
inline int g_touchX = 0, g_touchY = 0;

struct Panel_ST7796 {
  struct config_t {
    int pin_cs = -1, pin_rst = -1, pin_busy = -1;
    int panel_width = 0, panel_height = 0, offset_x = 0, offset_y = 0, offset_rotation = 0;
    bool readable = false, invert = false, rgb_order = false, dlen_16bit = false, bus_shared = false;
  };
  config_t config() { return c_; }
  void config(const config_t& c) { c_ = c; }
  void setBus(Bus_SPI*) {}
  void setLight(Light_PWM*) {}
  void setTouch(Touch_GT911*) {}
  config_t c_;
};

// ----------------------- gravação das operações de desenho ------------------
struct Op {
  std::string kind;  // fill | rect | hline | text
  int x = 0, y = 0, w = 0, h = 0;
  uint32_t c = 0, bg = 0;
  std::string s, font;
  float size = 1;
};
inline std::vector<Op> g_ops;
inline std::vector<Op> g_visible;  // textos ainda visíveis (não cobertos por um preenchimento posterior)
inline int g_overflow = 0;
inline std::string g_overflowText;  // o 1º texto que passou da borda (para o relatório)  // textos que (pela estimativa) passam da borda da tela
inline int g_screenW = 480, g_screenH = 320;
inline std::string g_lastQr;  // texto do último QR desenhado (o cenário confere o PIX)
inline int g_lastQrW = 0;

inline void lcdSnapshot(const char* path) {
  FILE* f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "[\n");
  for (size_t i = 0; i < g_ops.size(); i++) {
    const Op& o = g_ops[i];
    std::string esc;
    for (char ch : o.s) {
      if (ch == '"' || ch == '\\') esc += '\\';
      esc += ch;
    }
    fprintf(f, "{\"k\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"c\":%u,\"bg\":%u,\"s\":\"%s\",\"font\":\"%s\",\"size\":%.2f}%s\n",
            o.kind.c_str(), o.x, o.y, o.w, o.h, o.c, o.bg, esc.c_str(), o.font.c_str(), o.size,
            i + 1 < g_ops.size() ? "," : "");
  }
  fprintf(f, "]\n");
  fclose(f);
}

class LGFX_Device {
 public:
  void setPanel(Panel_ST7796*) {}
  bool init() { return true; }
  void setRotation(int r) {
    rot_ = r;
    const bool land = (r & 1);
    g_screenW = land ? 480 : 320;
    g_screenH = land ? 320 : 480;
  }
  void setBrightness(uint8_t) {}
  int width() const { return g_screenW; }
  int height() const { return g_screenH; }
  void fillScreen(uint32_t c) { fillRect(0, 0, g_screenW, g_screenH, c); }
  void fillRect(int x, int y, int w, int h, uint32_t c) { push("fill", x, y, w, h, c); apagar(x, y, w, h); }
  void drawRect(int x, int y, int w, int h, uint32_t c) { push("rect", x, y, w, h, c); }
  void drawFastHLine(int x, int y, int w, uint32_t c) { push("hline", x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint32_t c) { push("vline", x, y, 1, h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint32_t c) { push("rfill", x, y, w, h, c, r); apagar(x, y, w, h); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint32_t c) { push("rrect", x, y, w, h, c, r); }
  void fillCircle(int x, int y, int r, uint32_t c) { push("circle", x - r, y - r, 2 * r + 1, 2 * r + 1, c); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c) {
    Op o;
    o.kind = "tri"; o.x = x0; o.y = y0; o.w = x1; o.h = y1; o.c = c;
    o.s = std::to_string(x2) + "," + std::to_string(y2);
    g_ops.push_back(o);
  }
  void qrcode(const char* s, int x, int y, int w, uint8_t = 1) {
    Op o;
    o.kind = "qr"; o.x = x; o.y = y; o.w = w; o.h = w; o.s = s;
    g_lastQr = s;
    g_lastQrW = w;
    g_ops.push_back(o);
  }
  template <typename T>
  uint8_t getTouch(T* x, T* y) {
    if (!g_touchDown) return 0;
    *x = (T)g_touchX;
    *y = (T)g_touchY;
    return 1;
  }
  void setFont(const IFont* f) { font_ = f; }
  void setTextSize(float s) { size_ = s; }
  void setTextColor(uint32_t fg, uint32_t bg) { fg_ = fg; bg_ = bg; }
  int textWidth(const char* s) const { return (int)(strlen(s) * font_->charW * size_); }
  int fontHeight() const { return (int)(font_->charH * size_); }
  int drawString(const char* s, int x, int y) {
    Op o;
    o.kind = "text";
    o.x = x; o.y = y; o.c = fg_; o.bg = bg_; o.s = s; o.font = font_->name; o.size = size_;
    o.w = textWidth(s);
    o.h = (int)(font_->charH * size_);
    if (x + o.w > g_screenW || y + o.h > g_screenH || x < 0 || y < 0) {
      g_overflow++;
      if (g_overflowText.empty()) g_overflowText = o.s + " @" + std::to_string(x) + "," + std::to_string(y);
    }
    g_ops.push_back(o);
    g_visible.push_back(o);
    return o.w;
  }

 private:
  static void apagar(int x, int y, int w, int h) {
    std::vector<Op> v;
    for (auto& t : g_visible)
      if (!(t.x >= x && t.y >= y && t.x < x + w && t.y < y + h)) v.push_back(t);
    g_visible.swap(v);
  }
  void push(const char* k, int x, int y, int w, int h, uint32_t c, int r = 0) {
    Op o;
    o.kind = k; o.x = x; o.y = y; o.w = w; o.h = h; o.c = c; o.size = (float)r;
    g_ops.push_back(o);
  }
  int rot_ = 0;
  const IFont* font_ = &fonts::Font2;
  float size_ = 1;
  uint32_t fg_ = 0xFFFF, bg_ = 0;
};

}  // namespace lgfx
