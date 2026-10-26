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
namespace fonts {
inline IFont Font2{"Font2", 9, 16};
inline IFont Font4{"Font4", 14, 26};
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
inline int g_overflow = 0;  // textos que (pela estimativa) passam da borda da tela
inline int g_screenW = 480, g_screenH = 320;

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
  void fillRect(int x, int y, int w, int h, uint32_t c) { push("fill", x, y, w, h, c); }
  void drawRect(int x, int y, int w, int h, uint32_t c) { push("rect", x, y, w, h, c); }
  void drawFastHLine(int x, int y, int w, uint32_t c) { push("hline", x, y, w, 1, c); }
  void setFont(const IFont* f) { font_ = f; }
  void setTextSize(float s) { size_ = s; }
  void setTextColor(uint32_t fg, uint32_t bg) { fg_ = fg; bg_ = bg; }
  int textWidth(const char* s) const { return (int)(strlen(s) * font_->charW * size_); }
  int drawString(const char* s, int x, int y) {
    Op o;
    o.kind = "text";
    o.x = x; o.y = y; o.c = fg_; o.bg = bg_; o.s = s; o.font = font_->name; o.size = size_;
    o.w = textWidth(s);
    o.h = (int)(font_->charH * size_);
    if (x + o.w > g_screenW || y + o.h > g_screenH || x < 0 || y < 0) g_overflow++;
    g_ops.push_back(o);
    return o.w;
  }

 private:
  void push(const char* k, int x, int y, int w, int h, uint32_t c) {
    Op o;
    o.kind = k; o.x = x; o.y = y; o.w = w; o.h = h; o.c = c;
    g_ops.push_back(o);
  }
  int rot_ = 0;
  const IFont* font_ = &fonts::Font2;
  float size_ = 1;
  uint32_t fg_ = 0xFFFF, bg_ = 0;
};

}  // namespace lgfx
