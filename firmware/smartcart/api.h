// api.h
// Conversa do carrinho com a API (docs/API.md), na parte que não depende de Wi-Fi (C++ puro -> testável no PC):
//   - Pedido / Resposta: o que o loop pede à tarefa de rede e o que ela devolve (filas do FreeRTOS em rede_wifi.h;
//     no simulador, filas de mentira);
//   - Periodico: quando pedir de novo o catálogo e o status (a cada 5 min; depois de uma falha, mais cedo);
//   - EpcsDesconhecidos: EPCs lidos sem produto no catálogo, para o POST /status (sem repetir, no máximo 20);
//   - corpoStatus / erroDaResposta / esperaReconexaoMs;
//   - cobrança PIX (fase 7): corpoCobranca (POST /cobranca) e lerCobranca (resposta de /cobranca).
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "catalogo.h"

namespace api {

constexpr int MAX_DESCONHECIDOS = 20;  // EPCs por POST /status (a API aceita até 50)
constexpr size_t EPC_HEX = 24;          // EPC de 96 bits em hexadecimal
// Corpo dos pedidos: o maior é o POST /cobranca com 48 produtos ({"produto":123456,"qtd":99} = ~28 bytes cada).
// O status com 20 EPCs tem ~600 bytes.
constexpr size_t CORPO_MAX = 1500;
constexpr size_t TEXTO_MAX = 96;
constexpr size_t ID_MAX = 40;    // UUID (36) + folga
constexpr size_t PIX_MAX = 512;  // "copia e cola" do PIX (o do Asaas tem ~200 caracteres)
constexpr int MAX_ITENS_COBRANCA = 48;  // limite da API (produtos diferentes)

// ------------------------------ loop <-> tarefa de rede ------------------------------
enum TipoPedido : uint8_t {
  P_CATALOGO,
  P_STATUS,
  P_COBRANCA_CRIAR,     // POST /cobranca (corpo pronto: corpoCobranca)
  P_COBRANCA_VER,       // GET /cobranca/{venda}
  P_COBRANCA_CANCELAR,  // DELETE /cobranca/{venda}
};
inline bool ehCobranca(TipoPedido t) { return t >= P_COBRANCA_CRIAR; }

struct Pedido {
  TipoPedido tipo = P_CATALOGO;
  uint32_t versao = 0;         // P_CATALOGO: versão que o carrinho já tem
  char venda[ID_MAX] = "";     // P_COBRANCA_VER / _CANCELAR
  char corpo[CORPO_MAX] = "";  // P_STATUS / P_COBRANCA_CRIAR: JSON pronto
};

enum TipoResposta : uint8_t {
  R_WIFI,             // ok = conectou / caiu; texto = detalhes (IP, sinal)
  R_CATALOGO_NOVO,    // catalogo = catálogo novo, já validado e salvo na flash (o loop assume a posse e apaga)
  R_CATALOGO_IGUAL,   // 304: o carrinho já tem a versão atual
  R_STATUS_OK,        // POST /status aceito
  R_FALHA,            // pedido (tipo em "pedido") falhou; status = código HTTP (ou < 0: erro de rede); texto = motivo
  R_LOG,              // só uma linha de log (a tarefa de rede não escreve na tela nem na serial: quem faz é o loop)
  R_COBRANCA,         // resposta de um pedido de cobrança (sucesso OU falha): status HTTP (< 0 = erro de rede),
                      // situacao/venda/valor/pix lidos do JSON (lerCobranca) e texto = "erro" da API
};

struct Resposta {
  TipoResposta tipo = R_LOG;
  TipoPedido pedido = P_CATALOGO;
  bool ok = false;
  int status = 0;
  catalogo::Catalogo* catalogo = nullptr;
  char texto[TEXTO_MAX] = "";
  // R_COBRANCA
  char situacao[16] = "";  // "aguardando", "pago", "cancelado", "expirado"
  char venda[ID_MAX] = "";
  int32_t valor = 0;       // centavos, calculado pelo servidor
  char pix[PIX_MAX] = "";
};

// ------------------------------ agenda ------------------------------
// Uma tarefa periódica (catálogo ou status): pede na hora em que o carrinho liga e depois a cada "periodo" ms.
// Só um pedido de cada tipo fica pendente por vez (sem rede, ele espera na fila da tarefa até conectar).
// Se falhar, tenta de novo em "repetir" ms (sem esperar o período inteiro). Funciona com millis() dando a volta.
class Periodico {
 public:
  Periodico(uint32_t periodo, uint32_t repetir) : periodo_(periodo), repetir_(repetir) {}
  bool devePedir(uint32_t agora) const { return !pendente_ && (int32_t)(agora - proximo_) >= 0; }
  void pediu(uint32_t agora) {
    pendente_ = true;
    proximo_ = agora + periodo_;
  }
  void respondeu() { pendente_ = false; }
  void falhou(uint32_t agora) {
    pendente_ = false;
    if ((int32_t)(proximo_ - (agora + repetir_)) > 0) proximo_ = agora + repetir_;
  }
  void agoraMesmo(uint32_t agora) { proximo_ = agora; }  // ex.: a API disse que um produto sumiu
  bool pendente() const { return pendente_; }

 private:
  uint32_t periodo_, repetir_;
  uint32_t proximo_ = 0;
  bool pendente_ = false;
};

// ------------------------------ EPCs sem produto ------------------------------
// Guarda os EPCs lidos que não estão no catálogo, sem repetir, até MAX_DESCONHECIDOS (os que passarem disso ficam
// para o próximo envio, quando forem lidos de novo). O POST /status leva os "enviados" primeiros; quando a API
// confirma, eles saem da lista (os que chegaram no meio do caminho continuam).
class EpcsDesconhecidos {
 public:
  bool adicionar(const char* epcHex) {
    if (strlen(epcHex) != EPC_HEX) return false;
    for (int i = 0; i < n_; i++)
      if (!strcmp(epcs_[i], epcHex)) return false;
    if (n_ == MAX_DESCONHECIDOS) return false;
    memcpy(epcs_[n_], epcHex, EPC_HEX + 1);
    n_++;
    return true;
  }
  void confirmarEnvio(int enviados) {
    if (enviados <= 0) return;
    if (enviados > n_) enviados = n_;
    for (int i = enviados; i < n_; i++) memcpy(epcs_[i - enviados], epcs_[i], EPC_HEX + 1);
    n_ -= enviados;
  }
  int n() const { return n_; }
  const char* epc(int i) const { return epcs_[i]; }

 private:
  char epcs_[MAX_DESCONHECIDOS][EPC_HEX + 1] = {};
  int n_ = 0;
};

// Corpo do POST /status: {"bateria":82,"fw":"0.5.0","tags_desconhecidas":["E200...",...]}.
// bateria < 0 = null (sem medição). Devolve o tamanho (0 se não coube) e quantos EPCs foram em "enviados".
inline size_t corpoStatus(char* out, size_t cap, int bateria, const char* fw, const EpcsDesconhecidos& d, int& enviados) {
  enviados = 0;
  char b[8];
  if (bateria < 0) snprintf(b, sizeof b, "null");
  else snprintf(b, sizeof b, "%d", bateria > 100 ? 100 : bateria);
  int n = snprintf(out, cap, "{\"bateria\":%s,\"fw\":\"%s\",\"tags_desconhecidas\":[", b, fw);
  if (n < 0 || (size_t)n >= cap) return 0;
  for (int i = 0; i < d.n(); i++) {
    const int k = snprintf(out + n, cap - n, "%s\"%s\"", i ? "," : "", d.epc(i));
    if (k < 0 || (size_t)(n + k) + 3 > cap) break;  // sobra espaço para "]}"
    n += k;
    enviados++;
  }
  const int k = snprintf(out + n, cap - n, "]}");
  if (k < 0 || (size_t)(n + k) >= cap) return 0;
  return (size_t)(n + k);
}

// Tira o "erro" de uma resposta {"erro": "token invalido"}. Se não achar, copia o começo do corpo (sem quebras).
inline void erroDaResposta(const char* corpo, char* out, size_t cap) {
  if (!cap) return;
  out[0] = '\0';
  if (!corpo) return;
  const char* p = strstr(corpo, "\"erro\"");
  if (p) {
    p = strchr(p + 6, ':');
    if (p) p = strchr(p, '"');
  }
  size_t n = 0;
  if (p) {
    for (p++; *p && *p != '"' && n + 1 < cap; p++) out[n++] = (*p == '\\' && p[1]) ? *++p : *p;
  } else {
    for (p = corpo; *p && n + 1 < cap && n < 60; p++) out[n++] = (*p == '\n' || *p == '\r') ? ' ' : *p;
  }
  out[n] = '\0';
}

// Espera antes de tentar o Wi-Fi de novo: 1, 2, 4, 8, 16, 32 s e depois 60 s.
inline uint32_t esperaReconexaoMs(int tentativasFalhas) {
  if (tentativasFalhas < 0) tentativasFalhas = 0;
  if (tentativasFalhas >= 6) return 60000;
  return 1000u << tentativasFalhas;
}

// ------------------------------ cobrança PIX (fase 7) ------------------------------
struct ItemCobranca {
  int32_t produto;  // id do produto no catálogo
  int qtd;
};

// Corpo do POST /cobranca: {"sessao":"<uuid>","itens":[{"produto":7,"qtd":2},...]}. 0 se não coube.
inline size_t corpoCobranca(char* out, size_t cap, const char* sessao, const ItemCobranca* itens, int n) {
  int k = snprintf(out, cap, "{\"sessao\":\"%s\",\"itens\":[", sessao);
  if (k < 0 || (size_t)k >= cap) return 0;
  size_t usado = (size_t)k;
  for (int i = 0; i < n; i++) {
    k = snprintf(out + usado, cap - usado, "%s{\"produto\":%ld,\"qtd\":%d}", i ? "," : "", (long)itens[i].produto,
                 itens[i].qtd);
    if (k < 0 || usado + (size_t)k >= cap) return 0;
    usado += (size_t)k;
  }
  k = snprintf(out + usado, cap - usado, "]}");
  if (k < 0 || usado + (size_t)k >= cap) return 0;
  return usado + (size_t)k;
}

// Valor de "chave" num JSON simples (um objeto sem aninhamento, como as respostas de /cobranca).
// Devolve o ponteiro logo depois dos ":" (e espaços), ou nullptr.
inline const char* valorDaChave(const char* json, const char* chave) {
  if (!json) return nullptr;
  const size_t n = strlen(chave);
  for (const char* p = strchr(json, '"'); p; p = strchr(p + 1, '"')) {
    if (strncmp(p + 1, chave, n) || p[1 + n] != '"') continue;
    const char* q = p + 2 + n;
    while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
    if (*q != ':') continue;
    q++;
    while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
    return q;
  }
  return nullptr;
}

// Texto de "chave" (sem as aspas; \" \\ \/ tratados). false se não existe ou não é texto.
inline bool campoTexto(const char* json, const char* chave, char* out, size_t cap) {
  if (cap) out[0] = '\0';
  const char* p = valorDaChave(json, chave);
  if (!p || *p != '"' || !cap) return false;
  size_t n = 0;
  for (p++; *p && *p != '"'; p++) {
    char c = *p;
    if (c == '\\' && p[1]) c = *++p;
    if (n + 1 < cap) out[n++] = c;
  }
  out[n] = '\0';
  return *p == '"';
}

inline bool campoInteiro(const char* json, const char* chave, long& out) {
  const char* p = valorDaChave(json, chave);
  if (!p || !((*p >= '0' && *p <= '9') || *p == '-')) return false;
  char* fim = nullptr;
  out = strtol(p, &fim, 10);
  return fim != p;
}

// Lê uma resposta de /cobranca para a Resposta: {"venda_id","valor","status","pix_payload","expira_em"} (POST),
// {"status"} (GET/DELETE) ou {"erro", "status"?} (falha).
inline void lerCobranca(const char* json, Resposta& r) {
  campoTexto(json, "status", r.situacao, sizeof r.situacao);
  campoTexto(json, "venda_id", r.venda, sizeof r.venda);
  campoTexto(json, "pix_payload", r.pix, sizeof r.pix);
  long v = 0;
  r.valor = campoInteiro(json, "valor", v) ? (int32_t)v : 0;
  if (!campoTexto(json, "erro", r.texto, sizeof r.texto)) r.texto[0] = '\0';
}

}  // namespace api
