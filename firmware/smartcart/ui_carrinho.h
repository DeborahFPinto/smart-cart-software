// ui_carrinho.h
// Interface do carrinho (tela de toque 480x320, paisagem), desenhada com a LovyanGFX de lcd_ui.h.
//
// Telas:
//   LISTA      linhas "nome  [-] qtd [+]  preço" (a mais recente em cima), total, rolagem, [Finalizar]
//   DETALHE    toque no nome/preço: preço unitário, quantidade, subtotal, código; [Voltar] [Remover item]
//   CONFIRMA   "-" com quantidade 1 (ou "Remover item"): "Remover do carrinho?" [Cancelar] [Sim]
//   FINALIZAR  resumo da compra [Voltar] [Pagar com PIX] (com MODO_DEMO: QR de demonstração e [Simular pagamento])
//   PAGAMENTO  segue a máquina de estados (pagamento.h): "Gerando PIX...", QR do PIX + valor do servidor [Cancelar],
//              "Cancelando...", erro [Voltar] [Tentar de novo], PIX expirou [Voltar] [Gerar outro PIX]
//   OBRIGADO   pagamento aprovado; volta sozinho para a LISTA (carrinho esvaziado, RF10)
//   DIAG       a tela técnica (lcd_ui.h); aberta tocando no status do topo
//
// A tela não conhece o RFID nem o carrinho: recebe um CartView pronto e devolve ações (CartUiResultado).
// As linhas são referidas pelo id (CartUiItem::id), que não se repete quando um slot do carrinho é reaproveitado.
// Só redesenha as regiões que mudaram (chave de texto por região), para não piscar.
// As fontes FreeSans só têm ASCII: os textos daqui não têm acento.
#pragma once

#include <stdio.h>
#include <string.h>

#define CART_UI_MAX 48

struct CartUiItem {
  int idx = -1;      // índice em carrinho::Carrinho::linhas
  uint32_t id = 0;   // carrinho::Linha::id
  char nome[32] = "";
  char preco[20] = "";      // subtotal da linha (qtd x unitário)
  char precoUnit[20] = "";  // preço unitário
  int qtd = 0;
  char epcFim[16] = "";
  uint32_t adicionadoEm = 0;
};

struct CartView {
  bool moduloOk = false;
  int potenciaDbm = 0;
  int wifi = -1;     // 1 conectado, 0 sem rede, -1 firmware sem rede (sem ícone)
  int n = 0;         // linhas
  int unidades = 0;  // soma das quantidades
  CartUiItem itens[CART_UI_MAX];  // a mais recente primeiro
  int32_t totalCentavos = 0;
  int semPreco = 0;  // unidades sem preço cadastrado (fora do total)
  uint32_t agora = 0;
  // pagamento (pagamento.h)
  bool modoDemo = false;  // MODO_DEMO: "Simular pagamento" no lugar do PIX
  pagamento::Estado pagEstado = pagamento::OCIOSO;
  pagamento::Erro pagErro = pagamento::E_NENHUM;
  int32_t pagValor = 0;       // centavos, devolvido pelo servidor
  const char* pagPix = "";   // copia e cola do PIX (vira o QR)
  const char* pagMsg = "";   // mensagem do erro
  bool pagTentar = false;     // mostra "Tentar de novo"
};

enum CartUiAcao { UA_NADA, UA_MAIS, UA_MENOS, UA_REMOVER, UA_PAGO, UA_DIAG, UA_PAGAR, UA_PAG_CANCELAR, UA_PAG_TENTAR,
                  UA_PAG_VOLTAR };
struct CartUiResultado {
  CartUiAcao acao = UA_NADA;
  int idx = -1;
};

// Formata centavos como "R$ 1.234,56".
static void cuBRL(int32_t c, char* out, size_t cap) {
  const bool neg = c < 0;
  if (neg) c = -c;
  const long reais = (long)(c / 100), cent = (long)(c % 100);
  char r[16];
  if (reais >= 1000) snprintf(r, sizeof r, "%ld.%03ld", reais / 1000, reais % 1000);
  else snprintf(r, sizeof r, "%ld", reais);
  snprintf(out, cap, "%sR$ %s,%02ld", neg ? "-" : "", r, cent);
}

#if USE_LCD

enum CuTela { T_LISTA, T_DETALHE, T_CONFIRMA, T_FINALIZAR, T_PAGAMENTO, T_OBRIGADO, T_DIAG };

// ------------------------------- cores (tema claro) --------------------------
static const uint16_t K_BG = rgb565(243, 245, 247);
static const uint16_t K_CARD = rgb565(255, 255, 255);
static const uint16_t K_BRAND = rgb565(0, 122, 74);
static const uint16_t K_TXT = rgb565(28, 33, 40);
static const uint16_t K_SUB = rgb565(105, 114, 126);
static const uint16_t K_LINE = rgb565(221, 225, 231);
static const uint16_t K_ORANGE = rgb565(222, 110, 0);
static const uint16_t K_RED = rgb565(200, 40, 40);
static const uint16_t K_OFF = rgb565(200, 205, 212);
static const uint16_t K_HL = rgb565(222, 244, 231);
static const uint16_t K_WHITE = rgb565(255, 255, 255);
static const uint16_t K_DOT_OK = rgb565(140, 235, 170);
static const uint16_t K_DOT_BAD = rgb565(255, 120, 120);

#define FS9 (&lgfx::fonts::FreeSans9pt7b)
#define FS12 (&lgfx::fonts::FreeSans12pt7b)
#define FSB12 (&lgfx::fonts::FreeSansBold12pt7b)
#define FSB18 (&lgfx::fonts::FreeSansBold18pt7b)
#define FSB24 (&lgfx::fonts::FreeSansBold24pt7b)

// ------------------------------- layout (480x320) ----------------------------
static const int CU_W = 480;
static const int HDR_H = 44;
static const int LIST_Y = 44, LIST_ROW_H = 49, LIST_ROWS = 4;
static const int FOOT_Y = LIST_Y + LIST_ROWS * LIST_ROW_H;  // 240
static const int FOOT_H = 320 - FOOT_Y;                    // 80
// colunas de uma linha da lista: nome | ... | [-] qtd [+] | preço (alinhado à direita)
// O bloco [-] qtd [+] fica colado à coluna do preço, que tem a largura do MAIOR preço visível; o nome usa o resto.
static const int COL_NOME_X = 14, COL_QTD_W = 36, COL_BTN_W = 44, COL_PRECO_FIM = 468;
static const int COL_GAP_PRECO = 8, COL_GAP_NOME = 8;
static int colPrecoX = 360, colMaisX = 0, colQtdX = 0, colMenosX = 0, colNomeW = 0;  // recalculadas em cuColunas()
static void cuColunas(int larguraPreco) {
  if (larguraPreco < 56) larguraPreco = 56;
  if (larguraPreco > 140) larguraPreco = 140;
  colPrecoX = COL_PRECO_FIM - larguraPreco;
  colMaisX = colPrecoX - COL_GAP_PRECO - COL_BTN_W;
  colQtdX = colMaisX - COL_QTD_W;
  colMenosX = colQtdX - COL_BTN_W;
  colNomeW = colMenosX - COL_GAP_NOME - COL_NOME_X;
}

struct CuRet {
  int x, y, w, h;
  bool dentro(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
static const CuRet B_STATUS = {300, 0, 180, HDR_H};
static const CuRet B_SOBE = {196, FOOT_Y + 10, 60, 60};
static const CuRet B_DESCE = {262, FOOT_Y + 10, 60, 60};
static const CuRet B_FINALIZAR = {330, FOOT_Y + 10, 140, 60};
static const CuRet B_VOLTAR = {16, FOOT_Y + 10, 150, 60};
static const CuRet B_REMOVER_ITEM = {248, FOOT_Y + 10, 216, 60};
static const CuRet B_CANCELAR = {16, FOOT_Y + 10, 200, 60};
static const CuRet B_SIM = {232, FOOT_Y + 10, 232, 60};
static const CuRet B_PAGAR = {180, FOOT_Y + 10, 284, 60};
static const CuRet B_PAG_CANCELAR = {16, FOOT_Y + 10, 184, 60};  // embaixo da coluna da esquerda (o QR fica à direita)

// ------------------------------- estado da tela ------------------------------
static CuTela cuTela = T_LISTA;
static bool cuSujo = true;
static int cuScroll = 0;
static uint32_t cuSelId = 0;  // linha aberta no DETALHE / CONFIRMA
static uint32_t cuObrigadoAte = 0;
static char cuToast[48] = "";
static uint16_t cuToastCor = 0;
static uint32_t cuToastAte = 0;
static uint32_t cuDestaqueId = 0;
static uint32_t cuDestaqueAte = 0;
static bool cuRolarParaDestaque = false;

enum { CK_HDR, CK_BODY, CK_FOOT, CK_ROW0, CK_N = CK_ROW0 + LIST_ROWS };
static char cuKey[CK_N][160];
static bool cuMudou(int id, const char* key) {
  if (strncmp(cuKey[id], key, sizeof cuKey[id] - 1) == 0) return false;
  strncpy(cuKey[id], key, sizeof cuKey[id] - 1);
  cuKey[id][sizeof cuKey[id] - 1] = '\0';
  return true;
}

// ------------------------------- desenho básico ------------------------------
static int cuAltura(const lgfx::IFont* f) {
  tft.setFont(f);
  tft.setTextSize(1);
  return tft.fontHeight();
}

// Corta o texto (com "..") até caber em maxW pixels na fonte f.
static void cuCaber(char* s, int maxW, const lgfx::IFont* f) {
  tft.setFont(f);
  tft.setTextSize(1);
  size_t n = strlen(s);
  if (tft.textWidth(s) <= maxW) return;
  while (n > 2) {
    n--;
    s[n] = '\0';
    char t[64];
    snprintf(t, sizeof t, "%s..", s);
    if (tft.textWidth(t) <= maxW) {
      strcpy(s, t);
      return;
    }
  }
}

static void cuTexto(int x, int y, const char* s, uint16_t fg, uint16_t bg, const lgfx::IFont* f) {
  text(x, y, s, fg, bg, f);
}
static void cuTextoCentro(int cx, int y, const char* s, uint16_t fg, uint16_t bg, const lgfx::IFont* f) {
  tft.setFont(f);
  tft.setTextSize(1);
  text(cx - tft.textWidth(s) / 2, y, s, fg, bg, f);
}
static void cuTextoDireita(int xr, int y, const char* s, uint16_t fg, uint16_t bg, const lgfx::IFont* f) {
  tft.setFont(f);
  tft.setTextSize(1);
  text(xr - tft.textWidth(s), y, s, fg, bg, f);
}

// Botão arredondado. estilo: 0 cheio (bg), 1 contorno (cor = fg), 2 desabilitado
static void cuBotao(const CuRet& b, const char* rot, uint16_t cor, int estilo, const lgfx::IFont* f = FSB12) {
  const uint16_t fundoTela = K_CARD;
  if (estilo == 0) {
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, cor);
  } else {
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, fundoTela);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 10, estilo == 2 ? K_OFF : cor);
    tft.drawRoundRect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, 9, estilo == 2 ? K_OFF : cor);
  }
  const uint16_t fg = estilo == 0 ? K_WHITE : (estilo == 2 ? K_OFF : cor);
  const uint16_t bg = estilo == 0 ? cor : fundoTela;
  const int h = cuAltura(f);
  cuTextoCentro(b.x + b.w / 2, b.y + (b.h - h) / 2, rot, fg, bg, f);
}

// Botão "+" / "-" da linha (desenhado com barras: o "-" das fontes é fino demais).
static void cuBotaoQtd(int x, int y, bool mais, uint16_t cor) {
  const int h = LIST_ROW_H - 10;
  tft.fillRoundRect(x, y + 5, COL_BTN_W, h, 8, K_CARD);
  tft.drawRoundRect(x, y + 5, COL_BTN_W, h, 8, cor);
  tft.drawRoundRect(x + 1, y + 6, COL_BTN_W - 2, h - 2, 7, cor);
  const int cx = x + COL_BTN_W / 2, cy = y + 5 + h / 2;
  tft.fillRect(cx - 9, cy - 2, 18, 4, cor);
  if (mais) tft.fillRect(cx - 2, cy - 9, 4, 18, cor);
}

static void cuSeta(const CuRet& b, bool paraCima, bool ativa) {
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, K_CARD);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 10, ativa ? K_SUB : K_LINE);
  const uint16_t c = ativa ? K_TXT : K_OFF;
  const int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
  if (paraCima) tft.fillTriangle(cx - 14, cy + 8, cx + 14, cy + 8, cx, cy - 10, c);
  else tft.fillTriangle(cx - 14, cy - 8, cx + 14, cy - 8, cx, cy + 10, c);
}

// ------------------------------- regiões comuns ------------------------------
static void cuCabecalho(const CartView& v) {
  const bool toast = cuToast[0] && (int32_t)(v.agora - cuToastAte) < 0;
  char k[160];
  snprintf(k, sizeof k, "%d|%s|%u|%d|%d|%d", (int)cuTela, toast ? cuToast : "", (unsigned)cuToastCor, v.moduloOk,
           v.potenciaDbm, v.wifi);
  if (!cuMudou(CK_HDR, k)) return;
  const uint16_t bg = toast ? cuToastCor : K_BRAND;
  tft.fillRect(0, 0, CU_W, HDR_H, bg);
  char t[48];
  snprintf(t, sizeof t, "%s", toast ? cuToast : "SmartCart");
  cuCaber(t, 300, FSB12);
  cuTexto(14, (HDR_H - cuAltura(FSB12)) / 2, t, K_WHITE, bg, FSB12);
  char st[24];
  snprintf(st, sizeof st, v.moduloOk ? "RFID %d dBm" : "RFID OFF", v.potenciaDbm);
  tft.setFont(FS9);
  tft.setTextSize(1);
  const int w = tft.textWidth(st);
  const int xs = CU_W - 14 - w;
  tft.fillCircle(xs - 12, HDR_H / 2, 5, v.moduloOk ? K_DOT_OK : K_DOT_BAD);
  cuTexto(xs, (HDR_H - cuAltura(FS9)) / 2, st, K_WHITE, bg, FS9);
  if (v.wifi >= 0) {  // Wi-Fi: 3 barras cheias = conectado; só o contorno = sem rede
    const int x0 = xs - 12 - 5 - 14 - 20;
    for (int i = 0; i < 3; i++) {
      const int h = 6 + 5 * i, x = x0 + 7 * i, y = HDR_H / 2 + 8 - h;
      if (v.wifi) tft.fillRect(x, y, 5, h, K_WHITE);
      else tft.drawRect(x, y, 5, h, K_OFF);
    }
  }
}

static void cuLimparCorpo() { tft.fillRect(0, HDR_H, CU_W, 320 - HDR_H, K_BG); }

static void cuRodapeLimpo() {
  tft.fillRect(0, FOOT_Y, CU_W, FOOT_H, K_CARD);
  tft.drawFastHLine(0, FOOT_Y, CU_W, K_LINE);
}

static const CartUiItem* cuAcharItem(const CartView& v, uint32_t id) {
  for (int i = 0; i < v.n; i++)
    if (v.itens[i].id == id) return &v.itens[i];
  return nullptr;
}

// ------------------------------- telas ---------------------------------------
static void cuTelaLista(const CartView& v) {
  char k[160];
  // largura da coluna do preço = maior preço visível (o bloco [-] qtd [+] encosta nela)
  int larguraPreco = 0;
  tft.setFont(FSB12);
  tft.setTextSize(1);
  for (int r = 0; r < LIST_ROWS && cuScroll + r < v.n; r++) {
    const int w = tft.textWidth(v.itens[cuScroll + r].preco);
    if (w > larguraPreco) larguraPreco = w;
  }
  cuColunas(larguraPreco);
  // linhas
  for (int r = 0; r < LIST_ROWS; r++) {
    const int i = cuScroll + r;
    const int y = LIST_Y + r * LIST_ROW_H;
    const bool tem = i < v.n;
    const bool hl = tem && v.itens[i].id == cuDestaqueId && (int32_t)(v.agora - cuDestaqueAte) < 0;
    if (v.n == 0) snprintf(k, sizeof k, "vazio%d", r);
    else if (!tem) snprintf(k, sizeof k, "-");
    else snprintf(k, sizeof k, "%s|%d|%s|%d|%d", v.itens[i].nome, v.itens[i].qtd, v.itens[i].preco, hl, colPrecoX);
    if (!cuMudou(CK_ROW0 + r, k)) continue;
    if (v.n == 0) {
      if (r == 0) {
        tft.fillRect(0, LIST_Y, CU_W, LIST_ROWS * LIST_ROW_H, K_BG);
        const int cx = CU_W / 2;
        cuTextoCentro(cx, LIST_Y + 50, "Carrinho vazio", K_SUB, K_BG, FSB18);
        cuTextoCentro(cx, LIST_Y + 100, "Coloque o produto no carrinho", K_TXT, K_BG, FS12);
        cuTextoCentro(cx, LIST_Y + 130, "ele aparece aqui sozinho", K_SUB, K_BG, FS9);
      }
      continue;
    }
    if (!tem) {
      tft.fillRect(0, y, CU_W, LIST_ROW_H, K_BG);
      continue;
    }
    const CartUiItem& it = v.itens[i];
    const uint16_t bg = hl ? K_HL : K_CARD;
    tft.fillRect(0, y, CU_W, LIST_ROW_H, bg);
    if (hl) tft.fillRect(0, y, 5, LIST_ROW_H, K_BRAND);
    char nome[40];
    snprintf(nome, sizeof nome, "%s", it.nome);
    cuCaber(nome, colNomeW, FS12);
    const int ty = y + (LIST_ROW_H - cuAltura(FS12)) / 2;
    cuTexto(COL_NOME_X, ty, nome, K_TXT, bg, FS12);
    // "-" fica vermelho com quantidade 1 (o próximo toque pergunta se quer remover)
    cuBotaoQtd(colMenosX, y, false, it.qtd <= 1 ? K_RED : K_SUB);
    char q[8];
    snprintf(q, sizeof q, "%d", it.qtd);
    cuTextoCentro(colQtdX + COL_QTD_W / 2, y + (LIST_ROW_H - cuAltura(FSB12)) / 2, q, K_TXT, bg, FSB12);
    cuBotaoQtd(colMaisX, y, true, K_BRAND);
    char preco[24];
    snprintf(preco, sizeof preco, "%s", it.preco);
    cuCaber(preco, COL_PRECO_FIM - colPrecoX, FSB12);
    cuTextoDireita(COL_PRECO_FIM, ty, preco, K_TXT, bg, FSB12);
    tft.drawFastHLine(0, y + LIST_ROW_H - 1, CU_W, K_LINE);
  }
  // rodapé: total, rolagem, Finalizar
  char total[24], rotulo[40];
  cuBRL(v.totalCentavos, total, sizeof total);
  snprintf(rotulo, sizeof rotulo, "Total - %d %s%s", v.unidades, v.unidades == 1 ? "item" : "itens",
           v.semPreco ? " *" : "");
  const bool rola = v.n > LIST_ROWS;
  const bool sobe = cuScroll > 0, desce = cuScroll + LIST_ROWS < v.n;
  snprintf(k, sizeof k, "L|%s|%s|%d|%d|%d|%d", total, rotulo, v.n > 0, rola, sobe, desce);
  if (cuMudou(CK_FOOT, k)) {
    cuRodapeLimpo();
    cuCaber(rotulo, 172, FS9);
    cuTexto(16, FOOT_Y + 12, rotulo, K_SUB, K_CARD, FS9);  // "*" = há item sem preço (detalhado no Finalizar)
    cuCaber(total, 172, FSB18);
    cuTexto(16, FOOT_Y + 34, total, K_TXT, K_CARD, FSB18);
    if (rola) {
      cuSeta(B_SOBE, true, sobe);
      cuSeta(B_DESCE, false, desce);
    }
    cuBotao(B_FINALIZAR, "Finalizar", K_BRAND, v.n > 0 ? 0 : 2);
  }
}

static void cuTelaDetalhe(const CartView& v, const CartUiItem& it) {
  char k[160];
  const uint32_t min = (v.agora - it.adicionadoEm) / 60000;
  snprintf(k, sizeof k, "D|%lu|%s|%s|%d|%lu", (unsigned long)it.id, it.nome, it.preco, it.qtd, (unsigned long)min);
  if (cuMudou(CK_BODY, k)) {
    tft.fillRect(0, HDR_H, CU_W, FOOT_Y - HDR_H, K_BG);
    tft.fillRoundRect(16, HDR_H + 12, CU_W - 32, FOOT_Y - HDR_H - 24, 12, K_CARD);
    char nome[40];
    snprintf(nome, sizeof nome, "%s", it.nome);
    cuCaber(nome, CU_W - 64, FSB18);
    cuTexto(32, HDR_H + 22, nome, K_TXT, K_CARD, FSB18);
    char l[64];
    snprintf(l, sizeof l, "Preco unitario: %s", it.precoUnit);
    cuTexto(32, HDR_H + 66, l, K_TXT, K_CARD, FS12);
    snprintf(l, sizeof l, "Quantidade: %d", it.qtd);
    cuTexto(32, HDR_H + 94, l, K_TXT, K_CARD, FS12);
    snprintf(l, sizeof l, "Subtotal: %s", it.preco);
    cuTexto(32, HDR_H + 122, l, K_BRAND, K_CARD, FSB12);
    if (min == 0) snprintf(l, sizeof l, "EPC ...%s - adicionado agora", it.epcFim);
    else snprintf(l, sizeof l, "EPC ...%s - adicionado ha %lu min", it.epcFim, (unsigned long)min);
    cuCaber(l, CU_W - 64, FS9);
    cuTexto(32, HDR_H + 154, l, K_SUB, K_CARD, FS9);
  }
  if (cuMudou(CK_FOOT, "D")) {
    cuRodapeLimpo();
    cuBotao(B_VOLTAR, "< Voltar", K_SUB, 1);
    cuBotao(B_REMOVER_ITEM, "Remover item", K_RED, 0);
  }
}

static void cuTelaConfirma(const CartView&, const CartUiItem& it) {
  char k[160];
  const int cx = CU_W / 2;
  snprintf(k, sizeof k, "C|%lu|%s|%s|%d", (unsigned long)it.id, it.nome, it.preco, it.qtd);
  if (cuMudou(CK_BODY, k)) {
    tft.fillRect(0, HDR_H, CU_W, FOOT_Y - HDR_H, K_BG);
    tft.fillRoundRect(16, HDR_H + 12, CU_W - 32, FOOT_Y - HDR_H - 24, 12, K_CARD);
    cuTextoCentro(cx, HDR_H + 26, "Remover do carrinho?", K_RED, K_CARD, FSB18);
    char nome[40];
    snprintf(nome, sizeof nome, "%s", it.nome);
    cuCaber(nome, CU_W - 64, FSB18);
    cuTextoCentro(cx, HDR_H + 80, nome, K_TXT, K_CARD, FSB18);
    char l[48];
    snprintf(l, sizeof l, "%d x %s", it.qtd, it.precoUnit);
    cuTextoCentro(cx, HDR_H + 124, l, K_SUB, K_CARD, FS12);
  }
  if (cuMudou(CK_FOOT, "C")) {
    cuRodapeLimpo();
    cuBotao(B_CANCELAR, "Cancelar", K_SUB, 1);
    cuBotao(B_SIM, "Sim", K_RED, 0);
  }
}

static void cuTelaFinalizar(const CartView& v) {
  char k[160], total[24];
  cuBRL(v.totalCentavos, total, sizeof total);
  snprintf(k, sizeof k, "F|%d|%s|%d", v.unidades, total, v.semPreco);
  if (cuMudou(CK_BODY, k)) {
    tft.fillRect(0, HDR_H, CU_W, FOOT_Y - HDR_H, K_BG);
    cuTexto(16, HDR_H + 14, "Sua compra", K_TXT, K_BG, FSB18);
    char l[40];
    snprintf(l, sizeof l, "%d %s", v.unidades, v.unidades == 1 ? "item" : "itens");
    cuTexto(16, HDR_H + 60, l, K_SUB, K_BG, FS12);
    cuTexto(16, HDR_H + 96, "Total", K_SUB, K_BG, FS12);
    char t[24];
    snprintf(t, sizeof t, "%s", total);
    cuCaber(t, 250, FSB24);
    cuTexto(16, HDR_H + 122, t, K_BRAND, K_BG, FSB24);
    if (v.semPreco) {
      snprintf(l, sizeof l, "* %d sem preco cadastrado", v.semPreco);
      cuCaber(l, 260, FS9);
      cuTexto(16, HDR_H + 172, l, K_ORANGE, K_BG, FS9);
    }
    tft.fillRoundRect(300, HDR_H + 6, 168, 168, 8, K_CARD);
    if (v.modoDemo) {  // QR de demonstração (NÃO é um PIX)
      char qr[64];
      snprintf(qr, sizeof qr, "SMARTCART;DEMO;ITENS=%d;TOTAL=%ld.%02ld", v.unidades, (long)(v.totalCentavos / 100),
               (long)(v.totalCentavos % 100));
      tft.qrcode(qr, 308, HDR_H + 14, 152, 1);
      cuTextoCentro(384, HDR_H + 178, "QR de demonstracao", K_SUB, K_BG, FS9);
    } else if (v.semPreco) {
      // sem preço não dá para cobrar (o cliente sairia com o item sem pagar): tire do carrinho para pagar
      cuTextoCentro(384, HDR_H + 40, "Remova os itens", K_ORANGE, K_CARD, FS9);
      cuTextoCentro(384, HDR_H + 62, "sem preco para", K_ORANGE, K_CARD, FS9);
      cuTextoCentro(384, HDR_H + 84, "pagar com PIX", K_ORANGE, K_CARD, FS9);
    } else {
      cuTextoCentro(384, HDR_H + 44, "PIX", K_BRAND, K_CARD, FSB24);
      cuTextoCentro(384, HDR_H + 104, "o QR aparece", K_SUB, K_CARD, FS9);
      cuTextoCentro(384, HDR_H + 124, "na proxima tela", K_SUB, K_CARD, FS9);
    }
  }
  const bool bloqueado = !v.modoDemo && v.semPreco > 0;
  snprintf(k, sizeof k, "F|%d|%d", v.modoDemo, bloqueado);
  if (cuMudou(CK_FOOT, k)) {
    cuRodapeLimpo();
    cuBotao(B_VOLTAR, "< Voltar", K_SUB, 1);
    cuBotao(B_PAGAR, v.modoDemo ? "Simular pagamento" : "Pagar com PIX", K_BRAND, bloqueado ? 2 : 0);
  }
}

// Texto centrado em até duas linhas (quebra no espaço mais perto do meio); o que ainda não couber leva "..".
static void cuDuasLinhas(int cx, int y, const char* s, uint16_t cor, uint16_t bg, const lgfx::IFont* f, int maxW) {
  char a[96], b[96];
  snprintf(a, sizeof a, "%s", s);
  tft.setFont(f);
  tft.setTextSize(1);
  b[0] = '\0';
  if (tft.textWidth(a) > maxW) {
    const int n = (int)strlen(a);
    int corte = -1;
    for (int i = 0; i < n; i++)
      if (a[i] == ' ' && (corte < 0 || abs(i - n / 2) < abs(corte - n / 2))) corte = i;
    if (corte > 0) {
      snprintf(b, sizeof b, "%s", a + corte + 1);
      a[corte] = '\0';
    }
  }
  cuCaber(a, maxW, f);
  cuTextoCentro(cx, y, a, cor, bg, f);
  if (b[0]) {
    cuCaber(b, maxW, f);
    cuTextoCentro(cx, y + cuAltura(f) + 6, b, cor, bg, f);
  }
}

static uint32_t cuHash(const char* s) {
  uint32_t h = 5381;
  while (*s) h = h * 33 + (uint8_t)*s++;
  return h;
}

// Tela do pagamento: o que aparece segue o estado da máquina (pagamento.h).
static void cuTelaPagamento(const CartView& v) {
  char k[160];
  snprintf(k, sizeof k, "P|%d|%d|%ld|%d|%lu|%.80s", (int)v.pagEstado, (int)v.pagErro, (long)v.pagValor, v.pagTentar,
           (unsigned long)cuHash(v.pagPix), v.pagMsg);
  if (!cuMudou(CK_BODY, k)) return;
  tft.fillRect(0, HDR_H, CU_W, 320 - HDR_H, K_BG);
  const int cx = CU_W / 2;
  char l[96];
  switch (v.pagEstado) {
    case pagamento::CRIANDO:
      cuTextoCentro(cx, HDR_H + 56, "Gerando PIX...", K_TXT, K_BG, FSB18);
      cuTextoCentro(cx, HDR_H + 104, "aguarde um instante", K_SUB, K_BG, FS12);
      cuBotao(B_PAG_CANCELAR, "Cancelar", K_SUB, 1);
      break;
    case pagamento::AGUARDANDO: {
      cuTexto(16, HDR_H + 10, "Pague com PIX", K_TXT, K_BG, FSB12);
      cuTexto(16, HDR_H + 44, "Total", K_SUB, K_BG, FS12);
      char valor[24];
      cuBRL(v.pagValor, valor, sizeof valor);  // o valor que o SERVIDOR cobrou
      cuCaber(valor, 188, FSB18);
      cuTexto(16, HDR_H + 72, valor, K_BRAND, K_BG, FSB18);
      cuTexto(16, HDR_H + 118, "Aguardando", K_TXT, K_BG, FS12);
      cuTexto(16, HDR_H + 142, "pagamento...", K_TXT, K_BG, FS12);
      cuTexto(16, HDR_H + 172, "Use o app do banco", K_SUB, K_BG, FS9);
      // QR do PIX: 256 px (>= 200 px pedidos no plano); fundo branco com margem (zona de silêncio)
      tft.fillRect(212, HDR_H + 4, 264, 264, K_WHITE);
      tft.qrcode(v.pagPix, 216, HDR_H + 8, 256, 1);
      cuBotao(B_PAG_CANCELAR, "Cancelar", K_RED, 1);
      break;
    }
    case pagamento::CANCELANDO:
      cuTextoCentro(cx, HDR_H + 80, "Cancelando...", K_TXT, K_BG, FSB18);
      break;
    case pagamento::EXPIRADO:
      tft.fillRoundRect(16, HDR_H + 12, CU_W - 32, FOOT_Y - HDR_H - 24, 12, K_CARD);
      cuTextoCentro(cx, HDR_H + 30, "O PIX expirou", K_ORANGE, K_CARD, FSB18);
      cuTextoCentro(cx, HDR_H + 84, "Gere outro para pagar", K_TXT, K_CARD, FS12);
      cuTextoCentro(cx, HDR_H + 122, "Seu carrinho continua igual", K_SUB, K_CARD, FS9);
      cuBotao(B_CANCELAR, "< Voltar", K_SUB, 1);
      cuBotao(B_SIM, "Gerar outro PIX", K_BRAND, 0);
      break;
    case pagamento::ERRO: {
      tft.fillRoundRect(16, HDR_H + 12, CU_W - 32, FOOT_Y - HDR_H - 24, 12, K_CARD);
      const char* titulo = v.pagErro == pagamento::E_REDE  ? "Sem conexao"
                           : v.pagErro == pagamento::E_PIX ? "Falha ao gerar o PIX"
                                                           : "Pagamento recusado";
      cuTextoCentro(cx, HDR_H + 30, titulo, K_RED, K_CARD, FSB18);
      if (v.pagErro == pagamento::E_REDE) snprintf(l, sizeof l, "Confira o Wi-Fi e tente de novo");
      else foldAscii(v.pagMsg, l, sizeof l);  // a mensagem do servidor (já vem sem acento)
      cuDuasLinhas(cx, HDR_H + 76, l, K_TXT, K_CARD, FS12, CU_W - 64);
      cuTextoCentro(cx, HDR_H + 150, "Seu carrinho continua igual", K_SUB, K_CARD, FS9);
      cuBotao(B_CANCELAR, "< Voltar", K_SUB, 1);
      if (v.pagTentar) cuBotao(B_SIM, "Tentar de novo", K_BRAND, 0);
      break;
    }
    default:
      break;
  }
}

static void cuTelaObrigado(const CartView&) {
  if (!cuMudou(CK_BODY, "OB")) return;
  tft.fillRect(0, HDR_H, CU_W, 320 - HDR_H, K_BRAND);
  const int cx = CU_W / 2;
  tft.fillCircle(cx, HDR_H + 60, 34, K_WHITE);
  cuTextoCentro(cx, HDR_H + 60 - cuAltura(FSB18) / 2, "OK", K_BRAND, K_WHITE, FSB18);
  cuTextoCentro(cx, HDR_H + 118, "Pagamento aprovado!", K_WHITE, K_BRAND, FSB18);  // FSB24 nao cabe em 480 px
  cuTextoCentro(cx, HDR_H + 180, "Obrigado pela preferencia", K_WHITE, K_BRAND, FS12);
  cuTextoCentro(cx, HDR_H + 214, "O carrinho foi esvaziado", K_WHITE, K_BRAND, FS9);
}

// ------------------------------- API -----------------------------------------
static void cuIr(CuTela t) {
  if (t != cuTela) {
    cuTela = t;
    cuSujo = true;
  }
}

void cartUiInvalidar() { cuSujo = true; }
bool cartUiNoDiag() { return cuTela == T_DIAG; }
void cartUiSairDiag() { cuIr(T_LISTA); }
void cartUiToast(const char* msg, uint16_t cor, uint32_t ate) {
  snprintf(cuToast, sizeof cuToast, "%s", msg);
  cuToastCor = cor;
  cuToastAte = ate;
}
// Destaca a linha (id) até 'ate' e rola a lista até ela.
void cartUiDestacar(uint32_t id, uint32_t ate) {
  cuDestaqueId = id;
  cuDestaqueAte = ate;
  cuRolarParaDestaque = true;
}
void cartUiObrigado(uint32_t ate) {
  cuObrigadoAte = ate;
  cuIr(T_OBRIGADO);
}

void cartUiRender(const CartView& v) {
  // transições automáticas
  if (cuTela == T_OBRIGADO && (int32_t)(v.agora - cuObrigadoAte) >= 0) cuIr(T_LISTA);
  const CartUiItem* sel = nullptr;
  if (cuTela == T_DETALHE || cuTela == T_CONFIRMA) {
    sel = cuAcharItem(v, cuSelId);
    if (!sel) cuIr(T_LISTA);  // a linha saiu do carrinho (ex.: remoção automática)
  }
  if (cuTela == T_FINALIZAR && v.n == 0) cuIr(T_LISTA);
  // pagamento em andamento: a tela segue a máquina de estados (o diagnóstico continua acessível pelo topo)
  if (v.pagEstado == pagamento::OCIOSO) {
    if (cuTela == T_PAGAMENTO) cuIr(T_LISTA);
  } else if (v.pagEstado != pagamento::PAGO && cuTela != T_DIAG) {
    cuIr(T_PAGAMENTO);
  }
  if (cuRolarParaDestaque) {
    cuRolarParaDestaque = false;
    for (int i = 0; i < v.n; i++)
      if (v.itens[i].id == cuDestaqueId) cuScroll = (i / LIST_ROWS) * LIST_ROWS;
  }
  const int maxScroll = v.n > LIST_ROWS ? ((v.n - 1) / LIST_ROWS) * LIST_ROWS : 0;
  if (cuScroll > maxScroll) cuScroll = maxScroll;
  if (cuTela == T_DIAG) return;  // quem desenha é o lcd_ui.h

  if (cuSujo) {
    cuSujo = false;
    memset(cuKey, 0, sizeof cuKey);
    cuLimparCorpo();
  }
  cuCabecalho(v);
  switch (cuTela) {
    case T_LISTA: cuTelaLista(v); break;
    case T_DETALHE: cuTelaDetalhe(v, *sel); break;
    case T_CONFIRMA: cuTelaConfirma(v, *sel); break;
    case T_FINALIZAR: cuTelaFinalizar(v); break;
    case T_PAGAMENTO: cuTelaPagamento(v); break;
    case T_OBRIGADO: cuTelaObrigado(v); break;
    default: break;
  }
}

CartUiResultado cartUiToque(int x, int y, const CartView& v) {
  CartUiResultado r;
  if (y < HDR_H) {
    if (B_STATUS.dentro(x, y) && cuTela != T_CONFIRMA) {
      cuIr(T_DIAG);
      r.acao = UA_DIAG;
    }
    return r;
  }
  const CartUiItem* sel = cuAcharItem(v, cuSelId);
  switch (cuTela) {
    case T_LISTA:
      if (y < FOOT_Y) {
        const int i = cuScroll + (y - LIST_Y) / LIST_ROW_H;
        if (i >= v.n) break;
        const CartUiItem& it = v.itens[i];
        if (x >= colMenosX - 6 && x < colMenosX + COL_BTN_W + 4) {  // [-]
          if (it.qtd > 1) {
            r.acao = UA_MENOS;
            r.idx = it.idx;
          } else {
            cuSelId = it.id;
            cuIr(T_CONFIRMA);
          }
        } else if (x >= colMaisX - 4 && x < colMaisX + COL_BTN_W + 4) {  // [+]
          r.acao = UA_MAIS;
          r.idx = it.idx;
        } else if (x < colMenosX - 6 || x >= colPrecoX) {  // nome ou preço -> detalhe
          cuSelId = it.id;
          cuIr(T_DETALHE);
        }
      } else if (B_SOBE.dentro(x, y) && cuScroll > 0 && v.n > LIST_ROWS) {
        cuScroll -= LIST_ROWS;
      } else if (B_DESCE.dentro(x, y) && cuScroll + LIST_ROWS < v.n) {
        cuScroll += LIST_ROWS;
      } else if (B_FINALIZAR.dentro(x, y) && v.n > 0) {
        cuIr(T_FINALIZAR);
      }
      break;
    case T_DETALHE:
      if (B_VOLTAR.dentro(x, y)) cuIr(T_LISTA);
      else if (B_REMOVER_ITEM.dentro(x, y)) cuIr(T_CONFIRMA);
      break;
    case T_CONFIRMA:
      if (B_CANCELAR.dentro(x, y)) {
        cuIr(T_LISTA);
      } else if (B_SIM.dentro(x, y)) {
        if (sel) {
          r.acao = UA_REMOVER;
          r.idx = sel->idx;
        }
        cuIr(T_LISTA);
      }
      break;
    case T_FINALIZAR:
      if (B_VOLTAR.dentro(x, y)) cuIr(T_LISTA);
      else if (B_PAGAR.dentro(x, y) && v.modoDemo) r.acao = UA_PAGO;
      else if (B_PAGAR.dentro(x, y) && v.semPreco == 0) r.acao = UA_PAGAR;
      break;
    case T_PAGAMENTO:
      if (v.pagEstado == pagamento::CRIANDO || v.pagEstado == pagamento::AGUARDANDO) {
        if (B_PAG_CANCELAR.dentro(x, y)) r.acao = UA_PAG_CANCELAR;
      } else if (v.pagEstado == pagamento::ERRO || v.pagEstado == pagamento::EXPIRADO) {
        if (B_CANCELAR.dentro(x, y)) r.acao = UA_PAG_VOLTAR;
        else if (B_SIM.dentro(x, y) && v.pagTentar) r.acao = UA_PAG_TENTAR;
      }
      break;
    default:
      break;
  }
  return r;
}

#else  // USE_LCD == 0 -------------------------------------------------------
static const uint16_t K_BRAND = 0, K_ORANGE = 0;
void cartUiInvalidar() {}
bool cartUiNoDiag() { return false; }
void cartUiSairDiag() {}
void cartUiToast(const char*, uint16_t, uint32_t) {}
void cartUiDestacar(uint32_t, uint32_t) {}
void cartUiObrigado(uint32_t) {}
void cartUiRender(const CartView&) {}
CartUiResultado cartUiToque(int, int, const CartView&) { return CartUiResultado(); }
#endif
