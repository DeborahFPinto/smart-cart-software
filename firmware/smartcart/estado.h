// SmartCart - estado global: módulo RFID, estatísticas, tabela de tags do diagnóstico e o carrinho.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

static const uint32_t BAUD_CANDIDATES[] = {115200, 9600, 57600, 38400, 19200};

static yrm100::Parser parser;
static uint32_t currentBaud = RFID_BAUD;

// ---- estado do módulo ----
static bool moduleOk = false;
static bool searching = false;
static bool multiMode = false;
static bool startInMulti = RFID_START_MULTI;  // variável (e não só #define) para o simulador poder mudar
static bool verbose = false;
static bool ecoLeituras = RFID_ECHO_READS;  // "#R" a cada leitura (o experimento de alcance liga/desliga)
static bool dumpRaw = false;
static int powerDbm = RFID_POWER_DBM;
static const char* diagHint = "";

// ---- estatísticas ----
static uint32_t rxBytes = 0, tagReads = 0, noTagFrames = 0, pollsSent = 0;
static uint32_t lastRxByteMs = 0, lastFrameMs = 0;

// ---- última tag lida (para a tela) ----
static char lastEpcStr[2 * yrm100::MAX_EPC + 1] = "";
static int lastRssiVal = 0;

// ---- última resposta de comando (para request()) ----
static struct {
  bool ready = false;
  uint8_t cmd = 0;
  uint16_t plen = 0;
  uint8_t pl[yrm100::MAX_FRAME] = {0};
} resp;

// ---- tabela de tags ----
struct TagEntry {
  bool used = false;
  bool present = false;
  uint8_t epc[yrm100::MAX_EPC] = {0};
  uint8_t epcLen = 0;
  int8_t rssi = 0, rssiMax = -127;
  uint32_t firstSeen = 0, lastSeen = 0, reads = 0;
};
#define DIAG_MAX_TAGS 24
static TagEntry tags[DIAG_MAX_TAGS];

// ---- carrinho ----
static carrinho::Carrinho cart;

// ---- LED ----
static uint32_t ledOffAt = 0;

// ---- controle de polling ----
static bool pollOutstanding = false;
static uint32_t lastPollMs = 0;

// Resultado da detecção do módulo. Fica aqui em cima (antes da 1ª função) porque a Arduino IDE gera
// protótipos automáticos no início do sketch; se o tipo fosse declarado depois, a compilação falharia.
enum ProbeResult { PROBE_OK, PROBE_NO_BYTES, PROBE_GARBAGE };
