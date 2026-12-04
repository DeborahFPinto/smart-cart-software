// SmartCart - aplicação: produtos (catálogo ativo, catalogo_flash.h), montagem das telas, eventos do carrinho e toque.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

#if __has_include(<esp_random.h>)
#include <esp_random.h>  // esp_random(): número aleatório do hardware (no simulador vem do shim esp_system.h)
#endif

// Pagamento (fase 7): a máquina de estados e o modo de demonstração; o resto fica em "pagamento", mais abaixo.
static uint32_t aleatorio() { return esp_random(); }
static pagamento::Pagamento pag(aleatorio);
// Sem rede não há como cobrar: sem segredos.h (USE_REDE 0) o carrinho fica no modo de demonstração.
static bool modoDemo = MODO_DEMO || USE_REDE == 0;

// ============================== produtos ====================================
// Id do produto da tag no catálogo ativo, ou carrinho::SEM_PRODUTO se ela não está cadastrada.
// O carrinho agrupa as tags pelo id do produto (ajuste A5): o id não muda quando o catálogo é trocado.
static int produtoDaTag(const uint8_t* epc, uint8_t len) {
  const int p = (int)catalogoAtivo.produtoDaTag(epc, len);
  if (p == carrinho::SEM_PRODUTO) redeTagDesconhecida(epc, len);  // vai no próximo POST /status
  return p;
}

// Nome, preço unitário (centavos; -1 = sem preço) e EPC (hex) de uma linha do carrinho.
// Nome e preço vêm sempre do catálogo ATIVO (depois de uma troca de catálogo, valem os novos).
// Produto que saiu do catálogo com a linha no carrinho aparece como "Indisponivel", sem preço.
// Funciona também com a linha recém-removida (os dados ficam no slot) para os avisos.
static int32_t infoLinha(int li, char* nome, size_t nomeCap, char* epc, size_t epcCap) {
  const carrinho::Linha& l = cart.linhas[li];
  yrm100::toHex(l.epc, l.epcLen, epc, epcCap);
  const catalogo::Produto* p = l.produto != carrinho::SEM_PRODUTO ? catalogoAtivo.produto(l.produto) : nullptr;
  const size_t n = strlen(epc);
  const char* fim = epc + (n > 6 ? n - 6 : 0);
  if (p && p->nome[0]) snprintf(nome, nomeCap, "%s", p->nome);
  else if (l.produto != carrinho::SEM_PRODUTO && !p) snprintf(nome, nomeCap, "Indisponivel %s", fim);
  else snprintf(nome, nomeCap, "Tag %s", fim);
  return p ? p->preco : -1;
}

// Depois de trocar o catálogo (fase 5: download novo): redesenha com os nomes e preços novos.
static void aoTrocarCatalogo() {
  uiTick(true);
}

static void precoTexto(int32_t centavos, char* out, size_t cap) {
  if (centavos < 0) snprintf(out, cap, "R$ --");
  else cuBRL(centavos, out, cap);
}

// ================================== tela =====================================
static CartView cartView;  // estático: ~5 KB, grande demais para a pilha

static void buildCartView(CartView& v) {
  v.agora = millis();
  v.moduloOk = moduleOk;
  v.potenciaDbm = powerDbm;
  v.wifi = USE_REDE ? (rede.wifi ? 1 : 0) : -1;
  v.modoDemo = modoDemo;
  v.pagEstado = pag.estado();
  v.pagErro = pag.erro();
  v.pagValor = pag.valor();
  v.pagPix = pag.pix();
  v.pagMsg = pag.mensagem();
  v.pagTentar = pag.podeTentarDeNovo();
  v.totalCentavos = 0;
  v.semPreco = 0;
  v.unidades = 0;
  v.n = 0;
  char epc[2 * yrm100::MAX_EPC + 1];
  bool taken[carrinho::MAX_LINHAS] = {false};
  while (v.n < CART_UI_MAX) {  // a linha mais recente primeiro
    int best = -1;
    for (int i = 0; i < carrinho::MAX_LINHAS; i++) {
      const carrinho::Linha& l = cart.linhas[i];
      if (!l.usada || taken[i]) continue;
      if (best < 0 || l.id > cart.linhas[best].id) best = i;
    }
    if (best < 0) break;
    taken[best] = true;
    const carrinho::Linha& l = cart.linhas[best];
    CartUiItem& r = v.itens[v.n++];
    r.idx = best;
    r.id = l.id;
    r.qtd = l.qtd;
    r.adicionadoEm = l.adicionadoEm;
    const int32_t c = infoLinha(best, r.nome, sizeof r.nome, epc, sizeof epc);
    precoTexto(c, r.precoUnit, sizeof r.precoUnit);
    precoTexto(c < 0 ? -1 : c * l.qtd, r.preco, sizeof r.preco);
    const size_t n = strlen(epc);
    snprintf(r.epcFim, sizeof r.epcFim, "%s", epc + (n > 8 ? n - 8 : 0));
    v.unidades += l.qtd;
    if (c < 0) v.semPreco += l.qtd;
    else v.totalCentavos += c * l.qtd;
  }
}

static void buildUi(UiState& s) {
  s.moduleOk = moduleOk;
  s.searching = searching;
  s.multi = multiMode;
  s.baud = currentBaud;
  s.powerDbm = powerDbm;
  s.hint = diagHint;
  redeResumo(s.rede, sizeof s.rede);
  s.totalReads = tagReads;
  strncpy(s.lastEpc, lastEpcStr, sizeof s.lastEpc - 1);
  s.lastRssi = lastRssiVal;
  s.present = 0;
  s.shown = 0;
  bool taken[DIAG_MAX_TAGS] = {false};
  for (auto& e : tags)
    if (e.used && e.present) s.present++;
  // mostra as tags presentes na ordem de chegada (ordem estável, sem "pular" linhas)
  while (s.shown < UI_MAX_ROWS) {
    int best = -1;
    for (int i = 0; i < DIAG_MAX_TAGS; i++) {
      if (!tags[i].used || !tags[i].present || taken[i]) continue;
      if (best < 0 || tags[i].firstSeen < tags[best].firstSeen) best = i;
    }
    if (best < 0) break;
    taken[best] = true;
    epcToStr(tags[best], s.rows[s.shown].epc, sizeof s.rows[s.shown].epc);
    s.rows[s.shown].rssi = tags[best].rssi;
    s.shown++;
  }
}

static uint32_t lastUiMs = 0;
static bool inUiTick = false;
static void uiTick(bool force) {
#if USE_LCD
  if (inUiTick) return;
  if (!force && millis() - lastUiMs < UI_REFRESH_MS) return;
  inUiTick = true;
  lastUiMs = millis();
  // Módulo fora do ar (ou o usuário abriu o diagnóstico) -> tela técnica; senão, a tela do carrinho.
  static bool eraDiag = true;
  const bool diag = !moduleOk || searching || cartUiNoDiag();
  if (diag) {
    if (!eraDiag) uiDiagReset(moduleOk && cartUiNoDiag());
    UiState s;
    buildUi(s);
    uiRender(s);
  } else {
    if (eraDiag) cartUiInvalidar();
    buildCartView(cartView);
    cartUiRender(cartView);
  }
  eraDiag = diag;
  inUiTick = false;
#else
  (void)force;
#endif
}

// ================================ pagamento ==================================
// Fase 7 (RF06, RF09, RF10): a máquina de estados (pagamento.h) decide; aqui só executamos o que ela pede
// (pedido à API pela fila da rede, limpar o carrinho) e mostramos os avisos.
static api::Pedido pedidoPag;  // estático: ~1,6 KB, fora da pilha do loop
static const char* const NOME_ESTADO[] = {"ocioso", "criando", "aguardando", "cancelando", "pago", "expirado", "erro"};

static void pagExecutar(pagamento::Acao a, int profundidade = 0);

// Pedido de cobrança para a tarefa de rede. Sem Wi-Fi (ou fila cheia) falha na hora: a máquina recebe a mesma
// resposta de "sem rede" que viria depois do timeout, e o cliente não fica esperando à toa.
static void pagPedir(api::TipoPedido tipo, int profundidade) {
  bool foi = false;
#if USE_REDE
  if (rede.wifi) foi = transporteEnviar(pedidoPag);
#endif
  if (foi) return;
  LOG(PAGAMENTO, "sem rede: pedido %d nao foi", (int)tipo);
  const uint32_t agora = millis();
  pagamento::Acao a = pagamento::NADA;
  if (tipo == api::P_COBRANCA_CRIAR) a = pag.respostaCriar(agora, -1, "", "", 0, "", "");
  else if (tipo == api::P_COBRANCA_VER) a = pag.respostaConsulta(agora, pedidoPag.venda, -1, "");
  else a = pag.respostaCancelar(agora, pedidoPag.venda, -1, "");
  pagExecutar(a, profundidade + 1);
}

// Itens da cobrança: uma entrada por linha do carrinho que tem produto (linhas sem preço bloqueiam o botão antes).
static int pagItens(api::ItemCobranca* itens, int max) {
  int n = 0;
  for (int i = 0; i < carrinho::MAX_LINHAS && n < max; i++) {
    const carrinho::Linha& l = cart.linhas[i];
    if (!l.usada || l.produto == carrinho::SEM_PRODUTO) continue;
    itens[n].produto = l.produto;
    itens[n].qtd = l.qtd > 99 ? 99 : l.qtd;
    n++;
  }
  return n;
}

static void pagExecutar(pagamento::Acao a, int profundidade) {
  if (profundidade > 3) return;  // cada passo muda de estado: nunca deveria chegar aqui
  switch (a) {
    case pagamento::CRIAR: {
      static api::ItemCobranca itens[api::MAX_ITENS_COBRANCA];
      const int n = pagItens(itens, api::MAX_ITENS_COBRANCA);
      pedidoPag = api::Pedido();
      pedidoPag.tipo = api::P_COBRANCA_CRIAR;
      if (!api::corpoCobranca(pedidoPag.corpo, sizeof pedidoPag.corpo, pag.sessao(), itens, n)) {
        pagExecutar(pag.respostaCriar(millis(), 400, "", "", 0, "", "Carrinho grande demais"), profundidade + 1);
        return;
      }
      LOG(PAGAMENTO, "criar sessao %s, %d produto(s)", pag.sessao(), n);
      pagPedir(api::P_COBRANCA_CRIAR, profundidade);
      break;
    }
    case pagamento::CONSULTAR:
    case pagamento::CANCELAR:
      pedidoPag = api::Pedido();
      pedidoPag.tipo = a == pagamento::CONSULTAR ? api::P_COBRANCA_VER : api::P_COBRANCA_CANCELAR;
      snprintf(pedidoPag.venda, sizeof pedidoPag.venda, "%s", pag.venda());
      if (a == pagamento::CANCELAR) LOG(PAGAMENTO, "cancelar venda %s", pag.venda());
      pagPedir(pedidoPag.tipo, profundidade);
      break;
    case pagamento::LIMPAR_CARRINHO: {
      buildCartView(cartView);
      echo("#PAGO,%d,%ld\n", cartView.unidades, (long)pag.valor());
      say("Pagamento aprovado: carrinho esvaziado\n");
      LOG(PAGAMENTO, "pago: venda %s, %ld centavos", pag.venda(), (long)pag.valor());
      cart.limpar();  // as tags pagas ficam ignoradas até sumirem (carrinho.h)
      ledFlashGreen(600);
      cartUiObrigado(millis() + pagamento::PAGO_TELA_MS);
      break;
    }
    default:
      break;
  }
}

// Aviso na lista (no cabeçalho: cabe ~20 letras) quando o pagamento termina sem ser pago.
static void pagAvisos() {
  switch (pag.tomarMotivo()) {
    case pagamento::M_CARRINHO_MUDOU:
      cartUiToast("Carrinho mudou", K_ORANGE, millis() + 3500);
      break;
    case pagamento::M_CLIENTE:
      cartUiToast("Pagamento cancelado", K_ORANGE, millis() + 2500);
      break;
    case pagamento::M_NAO_CANCELOU:
      cartUiToast("Sem rede p/ cancelar", K_ORANGE, millis() + 3500);
      break;
    default:
      break;
  }
}

// Depois de cada evento: executa a ação, registra a troca de estado e atualiza a tela.
static void pagDepois(pagamento::Acao a) {
  static pagamento::Estado antes = pagamento::OCIOSO;
  pagExecutar(a);
  const pagamento::Estado agora = pag.estado();
  if (agora != antes) {
    if (agora == pagamento::ERRO) LOG(PAGAMENTO, "%s -> erro %d: %s", NOME_ESTADO[antes], (int)pag.erro(), pag.mensagem());
    else LOG(PAGAMENTO, "%s -> %s", NOME_ESTADO[antes], NOME_ESTADO[agora]);
    antes = agora;
    pagAvisos();
    uiTick(true);
  }
}

// rede.h: resposta de um pedido de cobrança.
static void aoResponderCobranca(const api::Resposta& r) {
  const uint32_t agora = millis();
  if (r.status < 0 || r.status >= 300) LOG(PAGAMENTO, "pedido %d: http %d %s", (int)r.pedido, r.status, r.texto);
  switch (r.pedido) {
    case api::P_COBRANCA_CRIAR:
      pagDepois(pag.respostaCriar(agora, r.status, r.situacao, r.venda, r.valor, r.pix, r.texto));
      break;
    case api::P_COBRANCA_VER:
      pagDepois(pag.respostaConsulta(agora, r.venda, r.status, r.situacao));
      break;
    case api::P_COBRANCA_CANCELAR:
      pagDepois(pag.respostaCancelar(agora, r.venda, r.status, r.situacao));
      break;
    default:
      break;
  }
}

// loop(): consultas a cada 3 s, prazos e a volta da tela "Pagamento aprovado".
static void pagamentoTick() { pagDepois(pag.tick(millis())); }

// Linhas para o PC (tools/monitor_carrinho.py):
//   #ADD,<EPC>,<RSSI>,<qtd>   #AUTO,<EPC da tag>,<ms sem leitura>,<qtd>   #QTD,<EPC da linha>,<qtd>   #DEL,<EPC da linha>
static void onCartEvent(const carrinho::Evento& ev) {
  if (ev.tipo == carrinho::EV_NADA) return;
  char nome[32] = "", epc[2 * yrm100::MAX_EPC + 1] = "", preco[20] = "";
  if (ev.linha >= 0) precoTexto(infoLinha(ev.linha, nome, sizeof nome, epc, sizeof epc), preco, sizeof preco);
  char t[64];
  switch (ev.tipo) {
    case carrinho::EV_ADICIONADO: {
      char epcTag[2 * yrm100::MAX_EPC + 1];
      const carrinho::Tag& tg = cart.tags[ev.tag];
      yrm100::toHex(tg.epc, tg.epcLen, epcTag, sizeof epcTag);
      if (ev.novaLinha) say("[+] %s  %s\n", nome, preco);
      else say("[+] %s  qtd %d\n", nome, ev.qtd);
      echo("#ADD,%s,%d,%d\n", epcTag, lastRssiVal, ev.qtd);
      ledFlashGreen();
      if (ev.novaLinha) snprintf(t, sizeof t, "+ %s  %s", nome, preco);
      else snprintf(t, sizeof t, "+ %s  (%d)", nome, ev.qtd);
      cartUiToast(t, K_BRAND, millis() + 2500);
      cartUiDestacar(cart.linhas[ev.linha].id, millis() + 2500);
      break;
    }
    case carrinho::EV_AUTO_REMOVIDO: {
      char epcTag[2 * yrm100::MAX_EPC + 1];
      const carrinho::Tag& tg = cart.tags[ev.tag];
      yrm100::toHex(tg.epc, tg.epcLen, epcTag, sizeof epcTag);
      const unsigned long s = (unsigned long)(ev.ausenteMs / 1000);
      if (ev.linhaRemovida) say("[auto] %s saiu do carrinho (%lu s sem leitura)\n", nome, s);
      else say("[auto] %s: qtd %d (%lu s sem leitura)\n", nome, ev.qtd, s);
      echo("#AUTO,%s,%lu,%d\n", epcTag, (unsigned long)ev.ausenteMs, ev.qtd);
      if (ev.linhaRemovida) snprintf(t, sizeof t, "%s saiu do carrinho", nome);
      else snprintf(t, sizeof t, "%s: agora %d", nome, ev.qtd);
      cartUiToast(t, K_ORANGE, millis() + 2500);
      break;
    }
    case carrinho::EV_QTD:
      say("%s: qtd %d\n", nome, ev.qtd);
      echo("#QTD,%s,%d\n", epc, ev.qtd);
      break;
    case carrinho::EV_REMOVIDO:
      say("[-] %s removido\n", nome);
      echo("#DEL,%s\n", epc);
      snprintf(t, sizeof t, "- %s removido", nome);
      cartUiToast(t, K_ORANGE, millis() + 2500);
      break;
    default:
      break;
  }
  // carrinho congelado durante o pagamento: qualquer mudança cancela a cobrança (o PIX não vale mais para estes itens)
  if (pag.estado() != pagamento::OCIOSO && pag.estado() != pagamento::PAGO) pagDepois(pag.carrinhoMudou(millis()));
  uiTick(true);
}

// Ações vindas da tela de toque.
static void onUiAction(const CartUiResultado& r) {
  const uint32_t now = millis();
  switch (r.acao) {
    case UA_MAIS:
      onCartEvent(cart.mais(r.idx, now));
      break;
    case UA_MENOS:
      onCartEvent(cart.menos(r.idx, now));
      break;
    case UA_REMOVER:
      onCartEvent(cart.removerLinha(r.idx));
      break;
    case UA_PAGAR:
      pagDepois(pag.finalizar(now));
      break;
    case UA_PAG_CANCELAR:
      pagDepois(pag.cancelar(now));
      break;
    case UA_PAG_TENTAR:
      pagDepois(pag.tentarDeNovo(now));
      break;
    case UA_PAG_VOLTAR:
      pagDepois(pag.voltar(now));
      break;
    case UA_PAGO: {  // MODO_DEMO: sem cobrança de verdade
      if (!modoDemo) break;
      buildCartView(cartView);
      echo("#PAGO,%d,%ld\n", cartView.unidades, (long)cartView.totalCentavos);
      say("Pagamento confirmado (simulado): carrinho esvaziado\n");
      cart.limpar();
      cartUiObrigado(now + 3500);
      break;
    }
    default:
      break;
  }
  uiTick(true);
}

static void pollTouch() {
  static bool estava = false;
  static uint32_t ultimoToque = 0, ultimaLeituraToque = 0;
  if (millis() - ultimaLeituraToque < 20) return;  // ~50 leituras/s do GT911
  ultimaLeituraToque = millis();
  int x = 0, y = 0;
  const bool agora = uiGetTouch(x, y);
  if (agora && !estava && millis() - ultimoToque > 180) {
    ultimoToque = millis();
    echo("#T,%d,%d\n", x, y);  // coordenadas do toque (para conferir a calibração pelo PC)
    if (cartUiNoDiag()) {
      if (y < 44) {  // topo da tela de diagnóstico = voltar
        cartUiSairDiag();
        uiTick(true);
      }
    } else if (moduleOk && !searching) {
      buildCartView(cartView);
      onUiAction(cartUiToque(x, y, cartView));
    }
  }
  estava = agora;
}
