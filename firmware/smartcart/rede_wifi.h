// SmartCart - transporte de rede do ESP32 (fase 5): Wi-Fi + HTTPS numa tarefa do FreeRTOS no NÚCLEO 0.
// O loop (núcleo 1) lê o RFID e desenha a tela; esta tarefa pode demorar o quanto for (conectar, TLS, baixar o
// catálogo) sem atrasar nada (RNF02, RNF08). As duas partes só conversam por filas (api::Pedido / api::Resposta).
// Regras desta tarefa: não escreve na tela nem na serial (no modo UART0 a serial é a linha do módulo e o loop
// também escreve nela) -> todo log vira uma api::Resposta R_LOG que o loop imprime; não mexe no catalogoAtivo.
// Catálogo novo: grava em /catalogo.tmp, lê e valida (catalogo.h), troca pelo /catalogo.json e entrega pronto.
// Faz parte do sketch smartcart.ino (só entra com USE_REDE 1). Precisa de segredos.h (ver segredos.exemplo.h).
#pragma once

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_log.h>
#include <new>

#include "segredos.h"

#define CATALOGO_TEMP "/catalogo.tmp"

static void tarefaRede(void*);

static QueueHandle_t filaPedidos = nullptr;    // loop -> tarefa (1 catálogo + 1 status pendentes, no máximo)
static QueueHandle_t filaRespostas = nullptr;  // tarefa -> loop

static void transporteIniciar() {
#if RFID_ON_UART0
  esp_log_level_set("*", ESP_LOG_NONE);  // logs do Wi-Fi iriam para a UART0, que é a linha do módulo
#endif
  filaPedidos = xQueueCreate(4, sizeof(api::Pedido));  // catálogo + status + até 2 de cobrança
  filaRespostas = xQueueCreate(8, sizeof(api::Resposta));
  // 16 KB de pilha (TLS + leitura do catálogo + respostas de ~700 bytes); prioridade 1, como o loop; núcleo 0.
  xTaskCreatePinnedToCore(tarefaRede, "rede", 16384, nullptr, 1, nullptr, 0);
}

// Pedidos de cobrança passam na frente (o cliente está esperando na tela); catálogo e status vão para o fim.
static bool transporteEnviar(const api::Pedido& p) {
  if (!filaPedidos) return false;
  return (api::ehCobranca(p.tipo) ? xQueueSendToFront(filaPedidos, &p, 0) : xQueueSend(filaPedidos, &p, 0)) == pdTRUE;
}

static bool transporteReceber(api::Resposta& r) {
  return filaRespostas && xQueueReceive(filaRespostas, &r, 0) == pdTRUE;
}

// ------------------------------ lado da tarefa ------------------------------
static void responder(api::Resposta& r, TickType_t espera = pdMS_TO_TICKS(2000)) {
  if (xQueueSend(filaRespostas, &r, espera) != pdTRUE && r.catalogo) {
    delete r.catalogo;  // o loop não pegou: não vaza memória (ele pede de novo daqui a pouco)
    r.catalogo = nullptr;
  }
}

static void avisar(const char* fmt, ...) {
  api::Resposta r;
  r.tipo = api::R_LOG;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r.texto, sizeof r.texto, fmt, ap);
  va_end(ap);
  responder(r, 0);  // log pode se perder se a fila estiver cheia
}

static void falha(api::TipoPedido pedido, int status, const char* motivo) {
  api::Resposta r;
  r.tipo = api::R_FALHA;
  r.pedido = pedido;
  r.status = status;
  snprintf(r.texto, sizeof r.texto, "%s", motivo);
  responder(r);
}

// Liga o HTTPClient na rota (caminho começa com "/"), com o token do carrinho e o timeout.
static bool abrir(HTTPClient& http, WiFiClientSecure& cli, const char* caminho) {
  char url[160];
  snprintf(url, sizeof url, "%s%s", API_URL, caminho);
  cli.setInsecure();  // TODO fase 8: validar o certificado do Supabase
  http.setConnectTimeout(REDE_TIMEOUT_MS);
  http.setTimeout(REDE_TIMEOUT_MS);
  http.setReuse(false);
  if (!http.begin(cli, url)) return false;
  http.addHeader("x-carrinho-token", CARRINHO_TOKEN);
  return true;
}

static void falhaHttp(api::TipoPedido pedido, HTTPClient& http, int status) {
  char motivo[api::TEXTO_MAX];
  if (status < 0) snprintf(motivo, sizeof motivo, "%s", HTTPClient::errorToString(status).c_str());
  else api::erroDaResposta(http.getString().c_str(), motivo, sizeof motivo);
  falha(pedido, status, motivo);
}

static void executarCatalogo(uint32_t versao) {
  WiFiClientSecure cli;
  HTTPClient http;
  char caminho[48];
  snprintf(caminho, sizeof caminho, "/catalogo?versao=%lu", (unsigned long)versao);
  if (!abrir(http, cli, caminho)) return falha(api::P_CATALOGO, -1, "url invalida");
  const uint32_t t0 = millis();
  const int status = http.GET();
  if (status == 304) {
    http.end();
    api::Resposta r;
    r.tipo = api::R_CATALOGO_IGUAL;
    return responder(r);
  }
  if (status != 200) {
    falhaHttp(api::P_CATALOGO, http, status);
    return http.end();
  }
  // 200: corpo direto para a flash (não cabe com folga na RAM)
  File tmp = LittleFS.open(CATALOGO_TEMP, "w");
  if (!tmp) {
    http.end();
    return falha(api::P_CATALOGO, 200, "nao abriu " CATALOGO_TEMP);
  }
  const int bytes = http.writeToStream(&tmp);
  tmp.close();
  http.end();
  if (bytes <= 0) {
    LittleFS.remove(CATALOGO_TEMP);
    return falha(api::P_CATALOGO, bytes, "download incompleto");
  }
  // valida lendo de volta (mesmo leitor da inicialização); só então vira o /catalogo.json
  catalogo::Catalogo* novo = new (std::nothrow) catalogo::Catalogo;
  if (!novo) {
    LittleFS.remove(CATALOGO_TEMP);
    return falha(api::P_CATALOGO, 200, "sem memoria para o catalogo");
  }
  File f = LittleFS.open(CATALOGO_TEMP, "r");
  const bool abriu = (bool)f;
  bool ok = false;
  if (abriu) {
    FonteArquivo fonte(f);
    ok = novo->carregar(fonte);
    f.close();
  }
  if (!ok) {
    char motivo[api::TEXTO_MAX];
    snprintf(motivo, sizeof motivo, "catalogo recusado: %s", abriu ? novo->erro() : "nao reabriu");
    delete novo;
    LittleFS.remove(CATALOGO_TEMP);
    return falha(api::P_CATALOGO, 200, motivo);
  }
  LittleFS.remove(CATALOGO_ARQUIVO);
  if (!LittleFS.rename(CATALOGO_TEMP, CATALOGO_ARQUIVO)) avisar("catalogo: nao renomeou (fica so na memoria)");
  avisar("catalogo baixado: %d bytes em %lu ms", bytes, (unsigned long)(millis() - t0));
  api::Resposta r;
  r.tipo = api::R_CATALOGO_NOVO;
  r.catalogo = novo;
  responder(r, portMAX_DELAY);
}

static void executarStatus(const char* corpo) {
  WiFiClientSecure cli;
  HTTPClient http;
  if (!abrir(http, cli, "/status")) return falha(api::P_STATUS, -1, "url invalida");
  http.addHeader("Content-Type", "application/json");
  const int status = http.POST((uint8_t*)corpo, strlen(corpo));
  if (status == 200) {
    api::Resposta r;
    r.tipo = api::R_STATUS_OK;
    responder(r);
  } else {
    falhaHttp(api::P_STATUS, http, status);
  }
  http.end();
}

// Cobrança PIX (fase 7): POST /cobranca, GET /cobranca/{id} ou DELETE /cobranca/{id}. Sempre responde com
// R_COBRANCA (sucesso ou falha), para a máquina de estados do pagamento (pagamento.h) decidir.
static void executarCobranca(const api::Pedido& p) {
  static api::Resposta r;  // estático: ~700 bytes fora da pilha
  r = api::Resposta();
  r.tipo = api::R_COBRANCA;
  r.pedido = p.tipo;
  WiFiClientSecure cli;
  HTTPClient http;
  char caminho[64];
  if (p.tipo == api::P_COBRANCA_CRIAR) snprintf(caminho, sizeof caminho, "/cobranca");
  else snprintf(caminho, sizeof caminho, "/cobranca/%s", p.venda);
  if (!abrir(http, cli, caminho)) {
    r.status = -1;
    snprintf(r.texto, sizeof r.texto, "url invalida");
    return responder(r);
  }
  int status;
  if (p.tipo == api::P_COBRANCA_CRIAR) {
    http.setTimeout(20000);  // a função espera o Asaas criar a cobrança (até 10 s do lado dela)
    http.addHeader("Content-Type", "application/json");
    status = http.POST((uint8_t*)p.corpo, strlen(p.corpo));
  } else if (p.tipo == api::P_COBRANCA_VER) {
    status = http.GET();
  } else {
    status = http.sendRequest("DELETE");
  }
  r.status = status;
  if (status > 0) {
    api::lerCobranca(http.getString().c_str(), r);
  } else {
    snprintf(r.texto, sizeof r.texto, "%s", HTTPClient::errorToString(status).c_str());
  }
  http.end();
  if (p.tipo != api::P_COBRANCA_CRIAR) snprintf(r.venda, sizeof r.venda, "%s", p.venda);  // GET/DELETE não trazem o id
  responder(r);
}

static void avisarWifi(bool conectado, const char* fmt, ...) {
  api::Resposta r;
  r.tipo = api::R_WIFI;
  r.ok = conectado;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r.texto, sizeof r.texto, fmt, ap);
  va_end(ap);
  responder(r);
}

// Conecta (esperando até 15 s). Sem sucesso, espera 1, 2, 4... até 60 s antes da próxima tentativa.
static bool garantirWifi() {
  static bool conectado = false;
  static int falhas = 0;
  if (WiFi.status() == WL_CONNECTED) return true;
  if (conectado) {
    conectado = false;
    avisarWifi(false, "(status %d)", (int)WiFi.status());
  }
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  const uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) vTaskDelay(pdMS_TO_TICKS(100));
  if (WiFi.status() == WL_CONNECTED) {
    conectado = true;
    falhas = 0;
    avisarWifi(true, "ip %s, sinal %d dBm, %lu ms", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(),
               (unsigned long)(millis() - t0));
    return true;
  }
  const uint32_t espera = api::esperaReconexaoMs(falhas++);
  avisar("wifi: sem conexao (status %d), nova tentativa em %lu s", (int)WiFi.status(), (unsigned long)(espera / 1000));
  vTaskDelay(pdMS_TO_TICKS(espera));
  return false;
}

static void tarefaRede(void*) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);  // a reconexão é feita aqui, com espera crescente
  static api::Pedido p;          // estático: ~650 bytes fora da pilha da tarefa
  for (;;) {
    if (!garantirWifi()) continue;
    if (xQueueReceive(filaPedidos, &p, pdMS_TO_TICKS(1000)) != pdTRUE) continue;
    if (p.tipo == api::P_CATALOGO) executarCatalogo(p.versao);
    else if (p.tipo == api::P_STATUS) executarStatus(p.corpo);
    else executarCobranca(p);
  }
}
