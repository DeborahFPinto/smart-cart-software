// SmartCart - configuração do firmware.
// Cada valor pode ser sobrescrito por -D na linha de comando (o simulador de testes faz isso);
// na Arduino IDE, edite aqui.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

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
// Depuração: LOG(MODULO, ...) manda "#LOG,MODULO,texto" ao PC (ver log.h). 1 = liga o log daquele módulo.
// Veja no PC com: python tools/monitor_carrinho.py --porta COM16 --log  (ou --log REDE para um módulo só)
#ifndef LOG_RFID
#define LOG_RFID 1
#endif
#ifndef LOG_CARRINHO
#define LOG_CARRINHO 0      // o carrinho já manda #ADD/#AUTO/#QTD/#DEL; ligue para detalhes extras
#endif
#ifndef LOG_REDE
#define LOG_REDE 1          // usado a partir da fase 5 (Wi-Fi e sincronização)
#endif
#ifndef LOG_PAGAMENTO
#define LOG_PAGAMENTO 1     // usado a partir da fase 7
#endif
#ifndef LOG_CATALOGO
#define LOG_CATALOGO 1      // origem (flash/reserva), versão, tamanho e heap livre ao carregar o catálogo
#endif

// Rede (fase 5; rede.h + rede_wifi.h). Wi-Fi, URL da API e token do carrinho ficam em segredos.h (fora do git).
//   USE_REDE 1 = Wi-Fi + HTTPS numa tarefa do FreeRTOS no núcleo 0 (padrão quando existe segredos.h)
//   USE_REDE 0 = sem rede (sem segredos.h, ou para testar só a leitura)
//   USE_REDE 2 = transporte de mentira do simulador de testes (test/sim)
#ifndef USE_REDE
#if __has_include("segredos.h")
#define USE_REDE 1
#else
#define USE_REDE 0
#endif
#endif
#ifndef FW_VERSAO
#define FW_VERSAO "0.7.0"   // vai no POST /status e aparece no admin
#endif
// MODO_DEMO 1 = sem cobrança de verdade: a tela Finalizar mostra um QR de demonstração e o botão "Simular pagamento"
// (o comportamento até a fase 6, útil para apresentar sem Wi-Fi). MODO_DEMO 0 = PIX real pela API (fase 7).
#ifndef MODO_DEMO
#define MODO_DEMO 0
#endif
#ifndef REDE_CATALOGO_MS
#define REDE_CATALOGO_MS 300000  // RF04: pergunta se o catálogo mudou a cada 5 min (e ao ligar)
#endif
#ifndef REDE_STATUS_MS
#define REDE_STATUS_MS 300000    // POST /status a cada 5 min (e ao ligar): o admin mostra "offline" após 10 min
#endif
#ifndef REDE_REPETIR_MS
#define REDE_REPETIR_MS 30000    // depois de uma falha (HTTP ou rede), tenta de novo em 30 s
#endif
#ifndef REDE_TIMEOUT_MS
#define REDE_TIMEOUT_MS 8000     // tempo máximo de cada pedido HTTPS
#endif
// ============================================================================

#define RFID_ON_UART0 ((RFID_RX_PIN) == 3 && (RFID_TX_PIN) == 1)
#if RFID_ON_UART0
#define RFID Serial   // UART0: mesma UART do USB. NUNCA usar Serial.print neste modo!
#else
#define RFID Serial2
#endif
