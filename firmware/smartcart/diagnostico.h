// SmartCart - diagnóstico: motivo do último reset e sonda do touch.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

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
