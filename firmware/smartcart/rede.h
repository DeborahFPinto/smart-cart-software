// SmartCart - rede, lado do loop (fase 5; RF04, RNF08).
// O loop NUNCA espera a rede: ele põe pedidos numa fila (catálogo e status, a cada 5 min) e, a cada volta, pega as
// respostas que já chegaram. Quem fala com o Wi-Fi e a API é o "transporte":
//   USE_REDE 1  rede_wifi.h: tarefa do FreeRTOS no núcleo 0 (Wi-Fi + HTTPS); baixa, valida e salva o catálogo
//               novo na flash e entrega pronto, então a troca aqui é instantânea (nunca no meio de uma leitura)
//   USE_REDE 2  o simulador de testes (test/sim/sim_test.cpp) define o transporte antes de incluir o sketch
//   USE_REDE 0  sem rede: nada é pedido
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

#include <utility>

// Transporte (não bloqueia). Enviar: false = fila cheia (tenta de novo na próxima volta). Receber: false = nada novo.
static void transporteIniciar();
static bool transporteEnviar(const api::Pedido& p);
static bool transporteReceber(api::Resposta& r);

static void aoTrocarCatalogo();  // app.h
static void aoResponderCobranca(const api::Resposta& r);  // app.h (fase 7)

static struct {
  bool wifi = false;          // conectado agora
  bool sincronizou = false;   // já recebeu uma resposta do catálogo (200 ou 304)
  uint32_t sincMs = 0;        // millis() dessa resposta
  char erro[48] = "";         // última falha (aparece no diagnóstico até o próximo pedido que der certo)
} rede;

static api::Periodico agendaCatalogo(REDE_CATALOGO_MS, REDE_REPETIR_MS);
static api::Periodico agendaStatus(REDE_STATUS_MS, REDE_REPETIR_MS);
static api::EpcsDesconhecidos desconhecidos;
static int desconhecidosEnviados = 0;  // quantos EPCs foram no POST /status que está pendente
static api::Pedido pedidoRede;         // estático: ~650 bytes, fora da pilha do loop

#if USE_REDE == 0
static void transporteIniciar() {}
static bool transporteEnviar(const api::Pedido&) { return false; }
static bool transporteReceber(api::Resposta&) { return false; }
#endif

// Chamada a cada leitura de uma tag que não está no catálogo: entra na lista do próximo POST /status.
static void redeTagDesconhecida(const uint8_t* epc, uint8_t len) {
#if USE_REDE
  if (len != catalogo::EPC_BYTES) return;
  char hex[2 * yrm100::MAX_EPC + 1];
  yrm100::toHex(epc, len, hex, sizeof hex);
  if (desconhecidos.adicionar(hex)) LOG(REDE, "tag sem cadastro: %s (%d na lista)", hex, desconhecidos.n());
#else
  (void)epc;
  (void)len;
#endif
}

static void redeIniciar() {
#if USE_REDE
  transporteIniciar();
#endif
}

static void tratarResposta(api::Resposta& r) {
  const uint32_t agora = millis();
  switch (r.tipo) {
    case api::R_WIFI:
      rede.wifi = r.ok;
      say(r.ok ? "Wi-Fi conectado\n" : "Wi-Fi caiu\n");
      LOG(REDE, "wifi %s %s", r.ok ? "conectado" : "caiu", r.texto);
      break;
    case api::R_CATALOGO_NOVO:
      agendaCatalogo.respondeu();
      rede.sincronizou = true;
      rede.sincMs = agora;
      rede.erro[0] = '\0';
      if (r.catalogo) {
        catalogoAtivo = std::move(*r.catalogo);  // o catálogo anterior é liberado aqui
        delete r.catalogo;
        r.catalogo = nullptr;
        origemCatalogo = "rede";
        motivoReserva = nullptr;
        say("Catalogo atualizado: versao %lu, %u produtos\n", (unsigned long)catalogoAtivo.versao(),
            (unsigned)catalogoAtivo.nProdutos());
        logCatalogo();
        aoTrocarCatalogo();
      }
      break;
    case api::R_CATALOGO_IGUAL:
      agendaCatalogo.respondeu();
      rede.sincronizou = true;
      rede.sincMs = agora;
      rede.erro[0] = '\0';
      LOG(REDE, "catalogo em dia (versao %lu)", (unsigned long)catalogoAtivo.versao());
      break;
    case api::R_STATUS_OK:
      agendaStatus.respondeu();
      desconhecidos.confirmarEnvio(desconhecidosEnviados);
      rede.erro[0] = '\0';
      LOG(REDE, "status enviado (%d tag(s) sem cadastro)", desconhecidosEnviados);
      desconhecidosEnviados = 0;
      break;
    case api::R_FALHA:
      if (r.pedido == api::P_CATALOGO) {
        agendaCatalogo.falhou(agora);
      } else {
        agendaStatus.falhou(agora);
        desconhecidosEnviados = 0;  // continuam na lista para o próximo envio
      }
      snprintf(rede.erro, sizeof rede.erro, "erro %s %d %.24s", r.pedido == api::P_CATALOGO ? "catalogo" : "status",
               r.status, r.texto);
      LOG(REDE, "%s falhou (%d): %s", r.pedido == api::P_CATALOGO ? "catalogo" : "status", r.status, r.texto);
      break;
    case api::R_LOG:
      LOG(REDE, "%s", r.texto);
      break;
    case api::R_COBRANCA:
      aoResponderCobranca(r);
      break;
  }
}

// Uma volta do loop: trata as respostas que chegaram e põe os pedidos que venceram. Nunca espera.
static void redeTick() {
#if USE_REDE
  static api::Resposta r;
  for (int i = 0; i < 4 && transporteReceber(r); i++) {
    tratarResposta(r);
    r = api::Resposta();
  }
  const uint32_t agora = millis();
  if (agendaCatalogo.devePedir(agora)) {
    pedidoRede = api::Pedido();
    pedidoRede.tipo = api::P_CATALOGO;
    pedidoRede.versao = catalogoAtivo.versao();
    if (transporteEnviar(pedidoRede)) agendaCatalogo.pediu(agora);
  }
  if (agendaStatus.devePedir(agora)) {
    pedidoRede = api::Pedido();
    pedidoRede.tipo = api::P_STATUS;
    int enviados = 0;
    if (api::corpoStatus(pedidoRede.corpo, sizeof pedidoRede.corpo, -1, FW_VERSAO, desconhecidos, enviados) &&
        transporteEnviar(pedidoRede)) {
      agendaStatus.pediu(agora);
      desconhecidosEnviados = enviados;
    }
  }
#endif
}

// Uma linha para a tela de diagnóstico: "WiFi ok | catalogo v17 (rede) | sinc ha 2 min".
static void redeResumo(char* out, size_t cap) {
  char sinc[52];
  if (rede.erro[0]) {
    snprintf(sinc, sizeof sinc, "%s", rede.erro);
  } else if (!rede.sincronizou) {
    snprintf(sinc, sizeof sinc, "sem sinc");
  } else {
    const uint32_t s = (millis() - rede.sincMs) / 1000;
    if (s < 60) snprintf(sinc, sizeof sinc, "sinc ha %lu s", (unsigned long)s);
    else snprintf(sinc, sizeof sinc, "sinc ha %lu min", (unsigned long)(s / 60));
  }
  snprintf(out, cap, "%s | catalogo v%lu (%s) | %s", USE_REDE ? (rede.wifi ? "WiFi ok" : "WiFi sem rede") : "sem rede",
           (unsigned long)catalogoAtivo.versao(), origemCatalogo, sinc);
}
