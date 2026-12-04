// carrinho.h
// Lógica do carrinho (C++ puro, sem Arduino -> testável no PC e reaproveitável no firmware final).
//
// ADICIONAR: qualquer leitura de uma tag que não está no carrinho adiciona o produto dela (sem filtro de RSSI).
//   Leituras seguidas da mesma tag não duplicam nada.
// AGRUPAR: tags do mesmo produto (mesmo id de produto do catálogo) viram UMA linha com quantidade = nº de tags.
//   Tag sem cadastro (produto = SEM_PRODUTO) vira uma linha própria.
// REMOVER (automático): uma tag do carrinho que fica cfg.ausenciaMs sem ser lida "saiu do cesto":
//   a quantidade da linha cai 1 (e a linha some quando chega a 0). Se ela voltar a ser lida, é adicionada de novo.
// AJUSTE MANUAL (tela): + / - mudam só a quantidade. Remover a linha (- com quantidade 1 + "Sim", ou "Remover item")
//   tira o produto do carrinho e IGNORA as tags dele enquanto elas continuarem sendo lidas (o produto ainda está no
//   cesto, senão voltaria na leitura seguinte). Depois de cfg.ausenciaMs sem leitura, elas voltam à regra normal.
//   limpar() (pagamento / cancelamento) faz o mesmo com o carrinho inteiro.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace carrinho {

constexpr size_t MAX_EPC = 62;
constexpr int MAX_TAGS = 64;    // tags conhecidas (no carrinho, ignoradas ou já fora)
constexpr int MAX_LINHAS = 48;  // produtos diferentes no carrinho
constexpr int QTD_MAX = 99;
constexpr int SEM_PRODUTO = -1;

struct Config {
  bool autoRemover = true;      // remoção automática por ausência
  uint32_t ausenciaMs = 7000;   // tempo sem leitura para considerar que a tag saiu do cesto
};

enum TipoEvento {
  EV_NADA,
  EV_ADICIONADO,     // linha = linha criada (novaLinha) ou que ganhou +1; tag = tag lida
  EV_AUTO_REMOVIDO,  // tag ficou ausenciaMs sem leitura: linha perdeu 1 (linhaRemovida se zerou); ausenteMs
  EV_QTD,            // ajuste manual (+/-) da linha
  EV_REMOVIDO,       // remoção manual da linha
};

struct Evento {
  TipoEvento tipo = EV_NADA;
  int linha = -1;
  int qtd = 0;  // quantidade da linha depois do evento (0 = linha saiu do carrinho)
  int tag = -1;
  bool novaLinha = false;
  bool linhaRemovida = false;
  uint32_t ausenteMs = 0;
};

struct Tag {
  bool usada = false;
  uint8_t epc[MAX_EPC] = {0};
  uint8_t epcLen = 0;
  int produto = SEM_PRODUTO;
  bool noCarrinho = false;  // conta na quantidade de uma linha
  bool ignorada = false;    // removida à mão / paga e ainda no cesto: não volta até sumir por ausenciaMs
  int linha = -1;
  uint32_t ultimaLeitura = 0;
};

struct Linha {
  bool usada = false;
  uint32_t id = 0;  // muda a cada linha criada (a tela usa para não confundir slots reaproveitados)
  int produto = SEM_PRODUTO;
  uint8_t epc[MAX_EPC] = {0};  // EPC da 1ª tag (nome provisório de produto sem cadastro)
  uint8_t epcLen = 0;
  int qtd = 0;
  uint32_t adicionadoEm = 0;
  uint32_t alteradoEm = 0;
};

class Carrinho {
 public:
  explicit Carrinho(const Config& c = Config()) : cfg(c) {}

  Config cfg;
  Tag tags[MAX_TAGS];
  Linha linhas[MAX_LINHAS];

  int nLinhas() const {
    int n = 0;
    for (const auto& l : linhas)
      if (l.usada) n++;
    return n;
  }
  int unidades() const {
    int n = 0;
    for (const auto& l : linhas)
      if (l.usada) n += l.qtd;
    return n;
  }
  bool linhaValida(int l) const { return l >= 0 && l < MAX_LINHAS && linhas[l].usada; }

  // Cada leitura de tag. produto = id do produto no catálogo (SEM_PRODUTO se a tag não está cadastrada).
  Evento leitura(const uint8_t* epc, uint8_t len, int produto, uint32_t agora) {
    Evento ev;
    const int ti = acharOuCriarTag(epc, len, produto, agora);
    if (ti < 0) return ev;
    Tag& t = tags[ti];
    t.ultimaLeitura = agora;
    if (t.noCarrinho || t.ignorada) return ev;

    int li = acharLinha(t);
    const bool nova = li < 0;
    if (nova) {
      li = criarLinha(t, agora);
      if (li < 0) return ev;  // carrinho cheio: ignora (a tag tenta de novo na próxima leitura)
    } else {
      Linha& l = linhas[li];
      if (l.qtd < QTD_MAX) l.qtd++;
      l.alteradoEm = agora;
    }
    t.noCarrinho = true;
    t.linha = li;
    ev.tipo = EV_ADICIONADO;
    ev.linha = li;
    ev.qtd = linhas[li].qtd;
    ev.tag = ti;
    ev.novaLinha = nova;
    return ev;
  }

  // Chamar periodicamente. Devolve UM evento por chamada: chame em laço até EV_NADA.
  Evento tick(uint32_t agora) {
    Evento ev;
    for (int i = 0; i < MAX_TAGS; i++) {
      Tag& t = tags[i];
      if (!t.usada) continue;
      const uint32_t ausente = agora - t.ultimaLeitura;
      if (ausente < cfg.ausenciaMs) continue;
      if (t.ignorada) t.ignorada = false;  // saiu do cesto: volta à regra normal
      if (!t.noCarrinho || !cfg.autoRemover) continue;
      t.noCarrinho = false;
      const int li = t.linha;
      t.linha = -1;
      if (!linhaValida(li)) continue;
      Linha& l = linhas[li];
      l.qtd--;
      l.alteradoEm = agora;
      ev.tipo = EV_AUTO_REMOVIDO;
      ev.linha = li;
      ev.tag = i;
      ev.ausenteMs = ausente;
      if (l.qtd <= 0) {
        l.qtd = 0;
        fecharLinha(li, false);
        ev.linhaRemovida = true;
      }
      ev.qtd = l.qtd;
      return ev;
    }
    return ev;
  }

  // Botão "+" da tela.
  Evento mais(int li, uint32_t agora) {
    Evento ev;
    if (!linhaValida(li) || linhas[li].qtd >= QTD_MAX) return ev;
    linhas[li].qtd++;
    linhas[li].alteradoEm = agora;
    ev.tipo = EV_QTD;
    ev.linha = li;
    ev.qtd = linhas[li].qtd;
    return ev;
  }

  // Botão "-" da tela. Com quantidade 1 não faz nada: a tela pergunta e chama removerLinha().
  Evento menos(int li, uint32_t agora) {
    Evento ev;
    if (!linhaValida(li) || linhas[li].qtd <= 1) return ev;
    linhas[li].qtd--;
    linhas[li].alteradoEm = agora;
    ev.tipo = EV_QTD;
    ev.linha = li;
    ev.qtd = linhas[li].qtd;
    return ev;
  }

  // Remoção manual da linha inteira (RF07). As tags dela ficam ignoradas até saírem do cesto.
  Evento removerLinha(int li) {
    Evento ev;
    if (!linhaValida(li)) return ev;
    fecharLinha(li, true);
    ev.tipo = EV_REMOVIDO;
    ev.linha = li;
    ev.linhaRemovida = true;
    return ev;
  }

  // Esvazia o carrinho (pagamento confirmado ou cancelamento da sessão - RF10).
  void limpar() {
    for (int i = 0; i < MAX_LINHAS; i++)
      if (linhas[i].usada) fecharLinha(i, true);
  }

 private:
  uint32_t proximoId = 1;

  // Fecha a linha. As tags ainda ligadas a ela saem do carrinho; ignorar=true as mantém fora enquanto forem lidas.
  // (ignorar=false: a linha zerou pela remoção automática; uma tag que continue sendo lida volta na próxima leitura.)
  void fecharLinha(int li, bool ignorar) {
    linhas[li].usada = false;  // os outros campos ficam (a tela ainda mostra o nome no aviso)
    for (auto& t : tags) {
      if (!t.usada || t.linha != li) continue;
      t.linha = -1;
      if (t.noCarrinho && ignorar) t.ignorada = true;
      t.noCarrinho = false;
    }
  }

  int acharLinha(const Tag& t) const {
    for (int i = 0; i < MAX_LINHAS; i++) {
      const Linha& l = linhas[i];
      if (!l.usada || l.produto != t.produto) continue;
      if (t.produto != SEM_PRODUTO) return i;
      if (l.epcLen == t.epcLen && memcmp(l.epc, t.epc, t.epcLen) == 0) return i;  // sem cadastro: 1 linha por tag
    }
    return -1;
  }

  int criarLinha(const Tag& t, uint32_t agora) {
    for (int i = 0; i < MAX_LINHAS; i++) {
      if (linhas[i].usada) continue;
      Linha& l = linhas[i];
      l = Linha();
      l.usada = true;
      l.id = proximoId++;
      l.produto = t.produto;
      l.epcLen = t.epcLen;
      memcpy(l.epc, t.epc, t.epcLen);
      l.qtd = 1;
      l.adicionadoEm = l.alteradoEm = agora;
      return i;
    }
    return -1;
  }

  int acharOuCriarTag(const uint8_t* epc, uint8_t len, int produto, uint32_t agora) {
    if (len > MAX_EPC) return -1;
    int livre = -1;
    for (int i = 0; i < MAX_TAGS; i++) {
      const Tag& t = tags[i];
      if (t.usada && t.epcLen == len && memcmp(t.epc, epc, len) == 0) return i;
      if (!t.usada && livre < 0) livre = i;
    }
    if (livre < 0) {  // tabela cheia: recicla a tag fora do carrinho vista há mais tempo (ignoradas por último)
      uint32_t pior = 0;
      bool piorIgnorada = true;
      for (int i = 0; i < MAX_TAGS; i++) {
        const Tag& t = tags[i];
        if (t.noCarrinho) continue;
        const uint32_t idade = agora - t.ultimaLeitura;
        const bool melhor = livre < 0 || (piorIgnorada && !t.ignorada) || (t.ignorada == piorIgnorada && idade > pior);
        if (melhor) {
          livre = i;
          pior = idade;
          piorIgnorada = t.ignorada;
        }
      }
      if (livre < 0) return -1;  // todas no carrinho: ignora a leitura
    }
    Tag& t = tags[livre];
    t = Tag();
    t.usada = true;
    t.epcLen = len;
    memcpy(t.epc, epc, len);
    t.produto = produto;
    return livre;
  }
};

}  // namespace carrinho
