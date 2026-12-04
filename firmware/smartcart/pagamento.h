// pagamento.h
// Pagamento PIX no carrinho (fase 7; RF06, RF09, RF10): máquina de estados em C++ puro (testada no PC,
// test/pagamento_test.cpp). Não fala com a rede nem desenha: recebe eventos (toque, resposta da rede, carrinho
// mudou, tempo) e devolve a Acao que o firmware deve executar (pedido à API ou limpar o carrinho).
//
//   OCIOSO --finalizar--> CRIANDO --200 aguardando--> AGUARDANDO --consulta "pago"--> PAGO --3,5 s--> OCIOSO
//                            |                            |  (GET a cada 3 s)
//                            |                            +--"expirado"--> EXPIRADO --gerar outro--> CRIANDO
//                            +--falha--> ERRO --tentar de novo--> CRIANDO          |
//   CRIANDO/AGUARDANDO --cancelar ou carrinho mudou--> CANCELANDO --DELETE--> OCIOSO (ou PAGO, se já tinha pago)
//
// SESSÃO (docs/API.md): UUID v4 gerado a cada finalização. "Tentar de novo" depois de erro de rede usa a MESMA sessão
// (se a cobrança chegou a ser criada, o servidor devolve a mesma, sem duplicar); depois de 502 ou de uma venda que já
// terminou (expirada/cancelada), usa uma sessão NOVA.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "api.h"

namespace pagamento {

enum Estado : uint8_t { OCIOSO, CRIANDO, AGUARDANDO, CANCELANDO, PAGO, EXPIRADO, ERRO };
enum Acao : uint8_t { NADA, CRIAR, CONSULTAR, CANCELAR, LIMPAR_CARRINHO };
enum Erro : uint8_t {
  E_NENHUM,
  E_REDE,      // sem resposta (Wi-Fi, timeout, 5xx): tentar de novo com a mesma sessão
  E_PIX,       // 502 do Asaas, ou a venda da sessão já terminou: tentar de novo com sessão nova
  E_RECUSADO,  // 4xx (valor mínimo, produto indisponível...): só voltar; a mensagem vem do servidor
};
enum Motivo : uint8_t { M_NENHUM, M_CLIENTE, M_CARRINHO_MUDOU, M_NAO_CANCELOU };

constexpr uint32_t CONSULTA_MS = 3000;      // GET /cobranca/{id} enquanto AGUARDANDO
constexpr int FALHAS_CONSULTA = 3;          // consultas seguidas sem resposta -> "Sem conexao"
constexpr uint32_t PAGO_TELA_MS = 3500;     // tela "Pagamento aprovado!"
constexpr uint32_t LIMITE_PEDIDO_MS = 45000;  // criar/cancelar sem resposta nenhuma (nem de erro) -> desiste
constexpr uint32_t LIMITE_CONSULTA_MS = 20000;  // consulta sem resposta (ex.: Wi-Fi caiu com ela na fila) = 1 falha

// UUID v4 a partir de 4 números aleatórios: "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx" (y = 8, 9, a ou b).
inline void uuidV4(const uint32_t r[4], char out[37]) {
  uint8_t b[16];
  for (int i = 0; i < 16; i++) b[i] = (uint8_t)(r[i / 4] >> (8 * (i % 4)));
  b[6] = (uint8_t)((b[6] & 0x0F) | 0x40);
  b[8] = (uint8_t)((b[8] & 0x3F) | 0x80);
  snprintf(out, 37, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3],
           b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

class Pagamento {
 public:
  explicit Pagamento(uint32_t (*aleatorio)()) : aleatorio_(aleatorio) {}

  // ------------------------------ comandos ------------------------------
  // Toque em "Pagar com PIX".
  Acao finalizar(uint32_t agora) {
    if (estado_ != OCIOSO && estado_ != PAGO) return NADA;
    novaSessao();
    return criar(agora);
  }

  // "Tentar de novo" (ERRO) ou "Gerar outro PIX" (EXPIRADO).
  Acao tentarDeNovo(uint32_t agora) {
    if (estado_ == EXPIRADO || (estado_ == ERRO && erro_ == E_PIX)) novaSessao();
    else if (!(estado_ == ERRO && erro_ == E_REDE)) return NADA;
    return criar(agora);
  }

  // "Cancelar" no QR (ou enquanto gera o PIX).
  Acao cancelar(uint32_t agora) { return desistir(agora, M_CLIENTE); }

  // Tag entrou ou saiu do carrinho: o PIX deixou de valer para estes itens.
  Acao carrinhoMudou(uint32_t agora) {
    if (estado_ == ERRO || estado_ == EXPIRADO) return voltarCom(agora, M_CARRINHO_MUDOU);
    return desistir(agora, M_CARRINHO_MUDOU);
  }

  // "Voltar" na tela de erro / PIX expirado.
  Acao voltar(uint32_t agora) {
    if (estado_ != ERRO && estado_ != EXPIRADO) return NADA;
    return voltarCom(agora, M_NENHUM);
  }

  // ------------------------------ respostas da API ------------------------------
  // http < 0 = sem resposta (rede). situacao/venda/valor/pix como em api::lerCobranca; msg = "erro" da API.
  Acao respostaCriar(uint32_t agora, int http, const char* situacao, const char* venda, int32_t valor, const char* pix,
                     const char* msg) {
    if (estado_ == CANCELANDO) {  // o cliente cancelou enquanto o PIX era gerado
      if (http == 200 && !strcmp(situacao, "pago")) return pago(agora);
      if (http == 200 && !strcmp(situacao, "aguardando") && venda[0]) {
        copiar(venda_, venda, sizeof venda_);
        return pedirCancelamento(agora);
      }
      return ocioso(motivo_);
    }
    if (estado_ != CRIANDO) return NADA;
    if (http == 200) {
      if (!strcmp(situacao, "pago")) return pago(agora);
      if (!strcmp(situacao, "aguardando") && venda[0] && pix[0]) {
        copiar(venda_, venda, sizeof venda_);
        copiar(pix_, pix, sizeof pix_);
        valor_ = valor;
        estado_ = AGUARDANDO;
        falhas_ = 0;
        consultando_ = false;
        proximaConsulta_ = agora + CONSULTA_MS;
        return NADA;
      }
      if (!strcmp(situacao, "expirado")) return expirado();
      return falhar(E_PIX, !strcmp(situacao, "cancelado") ? "O PIX foi cancelado" : "Resposta inesperada");
    }
    if (http == 502) return falhar(E_PIX, msg[0] ? msg : "falha no pix");
    if (http >= 400 && http < 500) return falhar(E_RECUSADO, msg[0] ? msg : "pedido recusado");
    return falhar(E_REDE, "Sem conexao");
  }

  // venda = a venda consultada (resposta atrasada de outra venda é ignorada).
  Acao respostaConsulta(uint32_t agora, const char* venda, int http, const char* situacao) {
    if (strcmp(venda, venda_)) return NADA;
    consultando_ = false;
    if (estado_ != AGUARDANDO) return NADA;
    proximaConsulta_ = agora + CONSULTA_MS;
    if (http == 200) {
      falhas_ = 0;
      if (!strcmp(situacao, "pago")) return pago(agora);
      if (!strcmp(situacao, "expirado")) return expirado();
      if (!strcmp(situacao, "cancelado")) return falhar(E_PIX, "O PIX foi cancelado");
      return NADA;  // aguardando
    }
    if (http == 404) return falhar(E_PIX, "Venda nao encontrada");
    if (++falhas_ >= FALHAS_CONSULTA) return falhar(E_REDE, "Sem conexao");
    return NADA;
  }

  Acao respostaCancelar(uint32_t agora, const char* venda, int http, const char* situacao) {
    if (estado_ != CANCELANDO || strcmp(venda, venda_)) return NADA;
    if (!strcmp(situacao, "pago")) return pago(agora);  // 409 "venda ja paga": pagou antes de cancelar
    if (http == 200) return ocioso(motivo_);
    // sem resposta: o PIX some do servidor sozinho em 15 min (expira_em); o carrinho não fica preso
    return ocioso(motivo_ == M_CARRINHO_MUDOU ? M_CARRINHO_MUDOU : M_NAO_CANCELOU);
  }

  // ------------------------------ tempo ------------------------------
  Acao tick(uint32_t agora) {
    if (estado_ == AGUARDANDO && !consultando_ && (int32_t)(agora - proximaConsulta_) >= 0) {
      consultando_ = true;
      consultaDesde_ = agora;
      return CONSULTAR;
    }
    if (estado_ == AGUARDANDO && consultando_ && (int32_t)(agora - consultaDesde_) >= (int32_t)LIMITE_CONSULTA_MS) {
      consultando_ = false;  // se a resposta chegar depois, ainda vale (é da mesma venda)
      proximaConsulta_ = agora;
      if (++falhas_ >= FALHAS_CONSULTA) return falhar(E_REDE, "Sem conexao");
    }
    if (estado_ == PAGO && (int32_t)(agora - pagoAte_) >= 0) return ocioso(M_NENHUM);
    // rede de segurança: a tarefa de rede sempre responde, mas se nada chegar o carrinho não fica preso
    if (estado_ == CRIANDO && (int32_t)(agora - desde_) >= (int32_t)LIMITE_PEDIDO_MS) return falhar(E_REDE, "Sem conexao");
    if (estado_ == CANCELANDO && (int32_t)(agora - desde_) >= (int32_t)LIMITE_PEDIDO_MS) return ocioso(M_NAO_CANCELOU);
    return NADA;
  }

  // ------------------------------ leitura ------------------------------
  Estado estado() const { return estado_; }
  Erro erro() const { return erro_; }
  const char* mensagem() const { return msg_; }
  const char* sessao() const { return sessao_; }
  const char* venda() const { return venda_; }
  const char* pix() const { return pix_; }
  int32_t valor() const { return valor_; }
  bool podeTentarDeNovo() const { return estado_ == EXPIRADO || (estado_ == ERRO && erro_ != E_RECUSADO); }
  // Por que voltou para a lista (para o aviso na tela). Lê uma vez só.
  Motivo tomarMotivo() {
    const Motivo m = aviso_;
    aviso_ = M_NENHUM;
    return m;
  }

 private:
  uint32_t (*aleatorio_)();
  Estado estado_ = OCIOSO;
  Erro erro_ = E_NENHUM;
  Motivo motivo_ = M_NENHUM;  // por que está cancelando
  Motivo aviso_ = M_NENHUM;   // aviso pendente para a tela
  char sessao_[37] = "";
  char venda_[api::ID_MAX] = "";
  char pix_[api::PIX_MAX] = "";
  char msg_[api::TEXTO_MAX] = "";
  int32_t valor_ = 0;
  bool consultando_ = false;  // um GET de cada vez
  int falhas_ = 0;
  uint32_t proximaConsulta_ = 0, consultaDesde_ = 0, pagoAte_ = 0, desde_ = 0;

  static void copiar(char* d, const char* s, size_t cap) {
    strncpy(d, s, cap - 1);
    d[cap - 1] = '\0';
  }
  void novaSessao() {
    uint32_t r[4];
    for (auto& x : r) x = aleatorio_();
    uuidV4(r, sessao_);
  }
  Acao criar(uint32_t agora) {
    estado_ = CRIANDO;
    erro_ = E_NENHUM;
    msg_[0] = '\0';
    venda_[0] = pix_[0] = '\0';
    valor_ = 0;
    desde_ = agora;
    return CRIAR;
  }
  Acao desistir(uint32_t agora, Motivo m) {
    if (estado_ == CRIANDO) {  // ainda sem venda: espera a resposta do POST para cancelar o que for criado
      estado_ = CANCELANDO;
      motivo_ = m;
      desde_ = agora;
      return NADA;
    }
    if (estado_ != AGUARDANDO) return NADA;
    motivo_ = m;
    return pedirCancelamento(agora);
  }
  Acao pedirCancelamento(uint32_t agora) {
    estado_ = CANCELANDO;
    desde_ = agora;
    return CANCELAR;
  }
  // Sai do ERRO/EXPIRADO. Se ficou uma cobrança aguardando no servidor (a rede caiu com o QR na tela), cancela.
  Acao voltarCom(uint32_t agora, Motivo m) {
    if (estado_ == ERRO && erro_ == E_REDE && venda_[0]) {
      motivo_ = m;
      return pedirCancelamento(agora);
    }
    return ocioso(m);
  }
  Acao pago(uint32_t agora) {
    estado_ = PAGO;
    pagoAte_ = agora + PAGO_TELA_MS;
    return LIMPAR_CARRINHO;
  }
  Acao expirado() {
    estado_ = EXPIRADO;
    return NADA;
  }
  Acao falhar(Erro e, const char* msg) {
    estado_ = ERRO;
    erro_ = e;
    copiar(msg_, msg, sizeof msg_);
    return NADA;
  }
  Acao ocioso(Motivo m) {
    estado_ = OCIOSO;
    aviso_ = m;
    motivo_ = M_NENHUM;
    venda_[0] = pix_[0] = '\0';
    return NADA;
  }
};

}  // namespace pagamento
