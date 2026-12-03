// experimento_alcance.h
// Firmware de DIAGNÓSTICO de alcance (só entra no build com RFID_EXPERIMENTO 1; incluído pelo .ino depois das
// funções do módulo). Com as tags PARADAS em lugares fixos, alterna sozinho entre configurações (10 s cada) e manda
// ao PC um resumo por janela. Comparando as janelas dá para separar as causas de pouco alcance:
//   faixa de frequência (US x EU x China), potência (26 x 20 dBm: queda de tensão na alimentação?),
//   inventário contínuo x simples, eco "#R" na linha RXD do módulo (modo UART0), sensibilidade do receptor.
// Linhas para o PC (tools/experimento_alcance.py):
//   #INFO,<0|1|2>,<texto>                versão de hardware/software/fabricante
//   #RSP,<rótulo>,<cmd>,<payload hex>    resposta crua de comandos de diagnóstico (ou TIMEOUT)
//   #EXPCFG,<ciclo>,<nome>,<ok região>,<ok potência>,<dBm lido>
//   #EXPT,<ciclo>,<nome>,<EPC>,<leituras>,<RSSI máx>,<RSSI médio x10>
//   #EXP,<ciclo>,<nome>,<leituras>,<tags>,<ms medidos>
#pragma once

#define EXP_JANELA_MS 10000
#define EXP_ASSENTAR_MS 600  // depois de trocar a configuração, espera isto antes de contar

struct ExpCfg {
  const char* nome;
  uint8_t regiao;
  int dbm;
  bool multi;  // inventário contínuo (true) ou simples (false)
  bool eco;    // "#R" a cada leitura (no modo UART0 chega também ao RXD do módulo)
  bool sens;   // receptor mais sensível (comando 0xF0), se o módulo aceitar
};
#if RFID_EXPERIMENTO == 2
// Varredura de potência (região US, inventário contínuo, sem eco). Resultado de 13/11/2026 (alimentação pela USB do
// notebook): 20 dBm leu 7-60x mais que 26 dBm -> procurar o ponto ótimo.
static const ExpCfg EXP_CFGS[] = {
    {"US15", yrm100::REGION_US, 15, true, false, false}, {"US18", yrm100::REGION_US, 18, true, false, false},
    {"US20", yrm100::REGION_US, 20, true, false, false}, {"US22", yrm100::REGION_US, 22, true, false, false},
    {"US24", yrm100::REGION_US, 24, true, false, false}, {"US26", yrm100::REGION_US, 26, true, false, false},
};
#else
static const ExpCfg EXP_CFGS[] = {
    {"US26", yrm100::REGION_US, 26, true, false, false},
    {"US20", yrm100::REGION_US, 20, true, false, false},
    {"EU26", yrm100::REGION_EU, 26, true, false, false},
    {"CN26", yrm100::REGION_CHINA900, 26, true, false, false},
    {"US26-simples", yrm100::REGION_US, 26, false, false, false},
    {"US26-eco", yrm100::REGION_US, 26, true, true, false},
    {"US26-sens", yrm100::REGION_US, 26, true, false, true},
};
#endif
static const int EXP_N = sizeof EXP_CFGS / sizeof EXP_CFGS[0];

static const uint8_t CMD_SET_DEMOD = 0xF0, CMD_GET_DEMOD = 0xF1, CMD_TEST_BLOCKING = 0xF2;

struct ExpTag {
  uint8_t epc[yrm100::MAX_EPC];
  uint8_t len;
  uint32_t leituras;
  int max;
  int32_t soma;
};
static ExpTag expTags[8];
static int expNTags = 0;
static uint32_t expLeituras = 0;
static int expIdx = -1, expCiclo = 0;
static uint32_t expTrocaEm = 0;
static bool expContando = false;
static uint8_t expDemodPadrao[4];
static bool expTemDemod = false;

static void expOnTag(const yrm100::Tag& t) {
  if (!expContando) return;
  expLeituras++;
  int i = 0;
  for (; i < expNTags; i++)
    if (expTags[i].len == t.epcLen && memcmp(expTags[i].epc, t.epc, t.epcLen) == 0) break;
  if (i == expNTags) {
    if (expNTags == (int)(sizeof expTags / sizeof expTags[0])) return;
    expNTags++;
    expTags[i] = ExpTag();
    memcpy(expTags[i].epc, t.epc, t.epcLen);
    expTags[i].len = t.epcLen;
    expTags[i].max = -127;
  }
  ExpTag& e = expTags[i];
  e.leituras++;
  e.soma += t.rssi;
  if (t.rssi > e.max) e.max = t.rssi;
}

// Manda um comando e ecoa a resposta crua (o PC não vê o que o módulo responde no modo UART0).
static bool expCru(const char* rotulo, uint8_t cmd, const uint8_t* pl, uint16_t n) {
  char hex[2 * yrm100::MAX_FRAME + 1];
  if (!request(cmd, pl, n, 800)) {
    echo("#RSP,%s,TIMEOUT\n", rotulo);
    return false;
  }
  yrm100::toHex(resp.pl, resp.plen, hex, sizeof hex);
  echo("#RSP,%s,%02X,%s\n", rotulo, resp.cmd, hex);
  return resp.cmd == cmd;
}

static void expFimJanela(uint32_t agora) {
  if (expIdx < 0 || !expContando) return;
  const ExpCfg& c = EXP_CFGS[expIdx];
  char epc[2 * yrm100::MAX_EPC + 1];
  for (int i = 0; i < expNTags; i++) {
    const ExpTag& e = expTags[i];
    yrm100::toHex(e.epc, e.len, epc, sizeof epc);
    echo("#EXPT,%d,%s,%s,%lu,%d,%ld\n", expCiclo, c.nome, epc, (unsigned long)e.leituras, e.max,
         (long)(e.soma * 10 / (int32_t)e.leituras));
  }
  echo("#EXP,%d,%s,%lu,%d,%lu\n", expCiclo, c.nome, (unsigned long)expLeituras, expNTags,
       (unsigned long)(agora - expTrocaEm - EXP_ASSENTAR_MS));
}

static void expAplicar(int idx) {
  const ExpCfg& c = EXP_CFGS[idx];
  if (multiMode) {
    stopMulti();
    multiMode = false;
  }
  ecoLeituras = c.eco;
  const bool okR = setRegion(c.regiao);
  const bool okP = setPower(c.dbm);
  float lido = -1;
  getPower(lido);
  if (expTemDemod) {
    uint8_t pl[4];
    memcpy(pl, expDemodPadrao, 4);
    if (c.sens) {  // +2 degraus no mixer, +1 no amplificador de FI, limiar de decisão ~0x60 mais baixo
      pl[0] = expDemodPadrao[0] + 2 > 6 ? 6 : expDemodPadrao[0] + 2;
      pl[1] = expDemodPadrao[1] + 1 > 7 ? 7 : expDemodPadrao[1] + 1;
      uint16_t thr = (uint16_t)((expDemodPadrao[2] << 8) | expDemodPadrao[3]);
      thr = thr > 0x00E0 ? thr - 0x0060 : 0x0080;
      pl[2] = (uint8_t)(thr >> 8);
      pl[3] = (uint8_t)thr;
    }
    expCru(c.sens ? "DEMOD-SENS" : "DEMOD-PADRAO", CMD_SET_DEMOD, pl, 4);
  }
  echo("#EXPCFG,%d,%s,%d,%d,%d\n", expCiclo, c.nome, okR, okP, (int)(lido + 0.5f));
  if (c.multi) {
    multiMode = true;
    startMulti();
  }
  char t[48];
  snprintf(t, sizeof t, "Teste de alcance: %s", c.nome);
  cartUiToast(t, K_ORANGE, millis() + EXP_JANELA_MS + EXP_ASSENTAR_MS);
  expIdx = idx;
  expTrocaEm = millis();
  expContando = false;
  expNTags = 0;
  expLeituras = 0;
}

static void expInicio() {
  tagHook = expOnTag;
  if (multiMode) {
    stopMulti();
    multiMode = false;
  }
  char s[48];
  for (uint8_t w = 0; w < 3; w++)
    if (getInfo(w, s, sizeof s)) echo("#INFO,%u,%s\n", (unsigned)w, s);
  // parâmetros do receptor (Mixer, IF, limiar): guardados para restaurar
  if (expCru("DEMOD-LIDO", CMD_GET_DEMOD, nullptr, 0) && resp.plen >= 4) {
    memcpy(expDemodPadrao, resp.pl, 4);
    expTemDemod = true;
  }
  // "bloqueio" na entrada do receptor por canal (portadora refletida pela antena): menor = antena mais casada
  const uint8_t regs[] = {yrm100::REGION_US, yrm100::REGION_EU, yrm100::REGION_CHINA900};
  const char* nomes[] = {"BLOQ-US", "BLOQ-EU", "BLOQ-CN"};
  for (int i = 0; i < 3; i++) {
    setRegion(regs[i]);
    expCru(nomes[i], CMD_TEST_BLOCKING, nullptr, 0);
  }
  expCiclo = 1;
  expAplicar(0);
}

static void expTick() {
  if (expIdx < 0) return;
  const uint32_t agora = millis();
  if (!expContando && agora - expTrocaEm >= EXP_ASSENTAR_MS) {
    expContando = true;
    expNTags = 0;
    expLeituras = 0;
  }
  if (agora - expTrocaEm >= EXP_ASSENTAR_MS + EXP_JANELA_MS) {
    expFimJanela(agora);
    int prox = expIdx;
    do {  // próxima configuração (pula a de sensibilidade se o módulo não aceitou o comando)
      if (++prox >= EXP_N) {
        prox = 0;
        expCiclo++;
      }
    } while (EXP_CFGS[prox].sens && !expTemDemod);
    expAplicar(prox);
  }
}
