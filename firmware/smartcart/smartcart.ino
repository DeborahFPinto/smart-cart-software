/*
  SmartCart - firmware do carrinho: ESP32-3248S035C + módulo YRM100 (UART) + LCD de toque

  Módulos (incluídos em ordem logo abaixo; compilados como um arquivo só):
    config.h      configuração (#define)          estado.h   variáveis globais (módulo, carrinho)
    log.h         say/usb/echo/LOG e LED          app.h      produtos, telas, eventos do carrinho, toque
    rfid.h        protocolo, detecção, inventário  comandos_usb.h / diagnostico.h  apoio
    catalogo_flash.h  catálogo da flash (LittleFS) ou de reserva (produtos.h)
    rede.h        sincronização (catálogo e status a cada 5 min) sem travar o loop; rede_wifi.h = Wi-Fi/HTTPS no núcleo 0
    carrinho.h, catalogo.h, api.h, texto.h, yrm100_proto.h (C++ puro, testados no PC), ui_carrinho.h, lcd_ui.h (telas)

  O que este sketch faz:
    1. Abre a UART do ESP32 nos pinos RFID_RX_PIN / RFID_TX_PIN
    2. Fala com o módulo: detecta o baud, lê versão/fabricante, desliga o "sleep",
       ajusta região e potência de RF
    3. Faz inventário contínuo (potência máxima) e monta o CARRINHO (ver carrinho.h):
         - qualquer leitura de uma tag adiciona o produto; tags do mesmo produto viram 1 linha com quantidade
         - tag sem leitura por CART_AUSENCIA_MS = saiu do cesto -> sai do carrinho sozinha
         - na tela: [-] / [+] ajustam a quantidade; [-] com quantidade 1 pergunta se remove
       A tela mostra os itens, os preços e o total. Nomes e preços vêm do CATÁLOGO (catalogo.h): o arquivo
       /catalogo.json da flash (LittleFS) ou, se ele não existir, o catálogo de reserva do produtos.h.
       Partição: "Huge APP (3MB No OTA/1MB SPIFFS)" (arduino-cli: --fqbn esp32:esp32:esp32:PartitionScheme=huge_app).
    4. Pisca o LED RGB da placa em verde a cada produto adicionado (opcional)

  LIGAÇÃO DO PROJETO: RFID_RX_PIN=3 / RFID_TX_PIN=1 ("modo UART0", conector P1 VIN/TX/RX/GND). Definitiva.
    - A UART0 é a mesma do USB: o Serial Monitor NÃO pode ser usado e Serial.print é proibido (iria para o
      módulo). Saída: tela (say) e linhas "#..." para o PC (echo / LOG, ver log.h e tools/monitor_carrinho.py).
    - Para GRAVAR: USB fora -> segurar BOOT -> USB dentro -> soltar (o módulo atrapalha a gravação).
  Só para bancada: qualquer outro par de pinos (ex.: RX=35 / TX=22, conector P3) usa a UART2 e deixa o
  Serial Monitor (USB, 115200) livre, com os comandos abaixo. O simulador de testes cobre os dois modos.

  Comandos no Serial Monitor (só no modo de bancada; terminar com Enter):
    h ajuda | i info do módulo | l lista tags | s estatísticas | v log de toda leitura
    d dump hexadecimal bruto | p<15..26> potência | r<n> região (2=US, 3=EU)
    m modo contínuo (multi-poll) | b refaz detecção de baud
*/

#include <Arduino.h>
#include <esp_system.h>
#include <stdarg.h>

#include "yrm100_proto.h"
#include "carrinho.h"
#include "catalogo.h"
#include "api.h"
#include "pagamento.h"
#include "produtos.h"

#include "config.h"
#include "lcd_ui.h"
#include "ui_carrinho.h"
#include "estado.h"
#include "log.h"
#include "catalogo_flash.h"
#include "rede.h"
#if USE_REDE == 1
#include "rede_wifi.h"
#endif
#include "app.h"
#include "rfid.h"
#include "comandos_usb.h"
#include "diagnostico.h"

// ================================ setup/loop ================================
static void announceReady() {
  say("\nPronto! Aproxime uma tag da antena do módulo.\n");
  echo("#READY,%lu,%d\n", (unsigned long)currentBaud, powerDbm);
  logCatalogo();  // aqui a linha para o PC já está aberta (no modo UART0 ela é a UART do módulo)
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
  carregarCatalogo();  // da flash, ou o de reserva (antes de ler qualquer tag)
  redeIniciar();       // Wi-Fi e sincronização em segundo plano (núcleo 0); não espera conectar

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
  redeTick();  // respostas da rede que já chegaram + pedidos que venceram (nunca espera)
  pagamentoTick();  // consulta do PIX, prazos e a volta da tela "Pagamento aprovado"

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
    LOG(RFID, "modulo mudo ha %lu ms", (unsigned long)(millis() - lastFrameMs));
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
