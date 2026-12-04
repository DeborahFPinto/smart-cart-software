// SmartCart - catálogo na flash (LittleFS): carrega /catalogo.json na inicialização; sem arquivo (ou com arquivo
// estragado) usa o catálogo de reserva compilado no firmware (produtos.h, gerado por tools/gerar_produtos_h.py).
// Quem grava o /catalogo.json é a rede (fase 5), com o JSON da rota GET /catalogo.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
// Partição: "Huge APP (3MB No OTA/1MB SPIFFS)" (a LittleFS usa a partição "spiffs" de 1 MB).
#pragma once

#include <LittleFS.h>

#define CATALOGO_ARQUIVO "/catalogo.json"

static catalogo::Catalogo catalogoAtivo;
static const char* origemCatalogo = "";  // "flash" ou "reserva" (aparece no log)

// Fonte de bytes de um arquivo da LittleFS, lida em blocos (o leitor do catalogo.h pede um byte de cada vez).
struct FonteArquivo {
  File& f;
  uint8_t buf[256];
  size_t n = 0, i = 0;
  explicit FonteArquivo(File& arq) : f(arq) {}
  int ler() {
    if (i == n) {
      n = f.read(buf, sizeof buf);
      i = 0;
      if (n == 0 || n > sizeof buf) return -1;
    }
    return buf[i++];
  }
};

static const char* motivoReserva = nullptr;  // por que a reserva foi usada (nullptr = veio da flash)

// Monta a LittleFS (formata se ela não existir ou estiver corrompida) e carrega o catálogo.
static void carregarCatalogo() {
  const char* motivo = nullptr;
  if (!LittleFS.begin(true)) {
    motivo = "flash sem LittleFS";
  } else if (!LittleFS.exists(CATALOGO_ARQUIVO)) {
    motivo = "sem catalogo na flash";
  } else {
    File f = LittleFS.open(CATALOGO_ARQUIVO, "r");
    if (!f) {
      motivo = "nao abriu o catalogo";
    } else {
      FonteArquivo fonte(f);
      if (!catalogoAtivo.carregar(fonte)) motivo = catalogoAtivo.erro();
      f.close();
    }
  }
  if (motivo) {
    origemCatalogo = "reserva";
    if (!catalogoAtivo.carregarTexto(CATALOGO_RESERVA)) motivo = catalogoAtivo.erro();  // só se o produtos.h estiver errado
  } else {
    origemCatalogo = "flash";
  }
  motivoReserva = motivo;
  say("Catalogo (%s): versao %lu, %u produtos, %u tags%s%s\n", origemCatalogo, (unsigned long)catalogoAtivo.versao(),
      (unsigned)catalogoAtivo.nProdutos(), (unsigned)catalogoAtivo.nTags(), motivo ? " - " : "", motivo ? motivo : "");
}

// Linha #LOG,CATALOGO para o PC. Chamada quando a linha já está aberta (announceReady): no modo UART0 o eco sai
// pela UART do módulo, que só é aberta no connectModule (antes disso a linha se perderia).
static void logCatalogo() {
  LOG(CATALOGO, "%s: versao %lu, %u produtos, %u tags, %u bytes, heap livre %lu%s%s", origemCatalogo,
      (unsigned long)catalogoAtivo.versao(), (unsigned)catalogoAtivo.nProdutos(), (unsigned)catalogoAtivo.nTags(),
      (unsigned)catalogoAtivo.bytes(), (unsigned long)esp_get_free_heap_size(), motivoReserva ? " - " : "",
      motivoReserva ? motivoReserva : "");
}
