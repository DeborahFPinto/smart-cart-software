// SmartCart - módulo RFID YRM100: envio/recepção, comandos, detecção do baud, inventário e presença das tags.
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

// ============================ envio / recepção ==============================
static void sendCmd(uint8_t cmd, const uint8_t* payload = nullptr, uint16_t plen = 0) {
  uint8_t buf[32];
  const size_t n = yrm100::buildCommand(cmd, payload, plen, buf, sizeof buf);
  if (!n) return;
  if (dumpRaw) printHexLine("TX> ", buf, n);
  RFID.write(buf, n);
  RFID.flush();
}

// buffer do dump bruto de RX (agrupa bytes que chegam juntos)
static uint8_t rawBuf[96];
static size_t rawLen = 0;
static void rawFlush() {
  if (rawLen) {
    printHexLine("RX< ", rawBuf, rawLen);
    rawLen = 0;
  }
}

static TagEntry* findOrAddTag(const yrm100::Tag& t, bool& isNew) {
  isNew = false;
  TagEntry* freeSlot = nullptr;
  for (auto& e : tags) {
    if (e.used && e.epcLen == t.epcLen && memcmp(e.epc, t.epc, t.epcLen) == 0) return &e;
    if (!e.used && !freeSlot) freeSlot = &e;
  }
  if (!freeSlot) {  // tabela cheia: recicla a que está há mais tempo sem ser vista
    freeSlot = &tags[0];
    for (auto& e : tags)
      if (e.lastSeen < freeSlot->lastSeen) freeSlot = &e;
  }
  *freeSlot = TagEntry();
  freeSlot->used = true;
  freeSlot->epcLen = t.epcLen;
  memcpy(freeSlot->epc, t.epc, t.epcLen);
  isNew = true;
  return freeSlot;
}

static void onTag(const yrm100::Tag& t) {
  tagReads++;
  const uint32_t now = millis();
  bool isNew;
  TagEntry* e = findOrAddTag(t, isNew);
  const bool reappeared = !isNew && !e->present;
  if (isNew || reappeared) e->firstSeen = now;
  e->lastSeen = now;
  e->rssi = t.rssi;
  if (t.rssi > e->rssiMax) e->rssiMax = t.rssi;
  e->reads++;
  e->present = true;

  char epc[2 * yrm100::MAX_EPC + 1];
  epcToStr(*e, epc, sizeof epc);
  strncpy(lastEpcStr, epc, sizeof lastEpcStr - 1);
  lastRssiVal = t.rssi;
  if (ecoLeituras) echo("#R,%s,%d\n", epc, t.rssi);
  if (tagHook) tagHook(t);
  onCartEvent(cart.leitura(t.epc, t.epcLen, produtoDaTag(t.epc, t.epcLen), now));
  if (isNew || reappeared) {
    usb("[+] TAG %s  RSSI %d dBm\n", epc, t.rssi);  // presença (diagnóstico); a tela mostra o carrinho
    echo("#TAG+,%s,%d\n", epc, t.rssi);
    usb("    PC %04X  CRC %04X\n", t.pc, t.crc);
  } else if (verbose) {
    usb("    leitura %s  RSSI %d dBm  (#%lu)\n", epc, t.rssi, (unsigned long)e->reads);
  }
}

static void onFrame(const yrm100::Frame& f) {
  lastFrameMs = millis();
  yrm100::Tag t;
  if (yrm100::parseTagNotice(f, t)) {
    pollOutstanding = false;
    onTag(t);
    return;
  }
  if (yrm100::isNoTag(f)) {
    pollOutstanding = false;
    noTagFrames++;
    return;
  }
  if (f.type == yrm100::TYPE_RESPONSE) {  // resposta a um comando de configuração
    resp.cmd = f.cmd;
    resp.plen = f.plen < sizeof resp.pl ? f.plen : sizeof resp.pl;
    memcpy(resp.pl, f.payload, resp.plen);
    resp.ready = true;
    if (dumpRaw) usb("    resposta cmd=0x%02X PL=%u\n", f.cmd, f.plen);
    return;
  }
  if (dumpRaw) usb("    frame ignorado type=0x%02X cmd=0x%02X PL=%u\n", f.type, f.cmd, f.plen);
}

// Lê tudo que chegou na UART e alimenta o parser
static void pumpRx() {
  while (RFID.available()) {
    const uint8_t b = (uint8_t)RFID.read();
    rxBytes++;
    lastRxByteMs = millis();
    if (dumpRaw) {
      if (rawLen < sizeof rawBuf) rawBuf[rawLen++] = b;
      if (rawLen == sizeof rawBuf) rawFlush();
    }
    if (parser.feed(b)) onFrame(parser.frame());
    while (parser.next()) onFrame(parser.frame());
  }
  // frame incompleto parado há muito tempo -> descarta
  if (parser.pending() && millis() - lastRxByteMs > 80) parser.reset();
  if (dumpRaw && rawLen && millis() - lastRxByteMs > 4) rawFlush();
}

// Envia um comando e espera a resposta correspondente (ou erro 0xFF)
static bool request(uint8_t cmd, const uint8_t* payload, uint16_t plen, uint32_t timeoutMs = 400) {
  // se um inventário simples ainda está em andamento, espera ele terminar antes de falar de novo
  const uint32_t w0 = millis();
  while (!multiMode && pollOutstanding && millis() - w0 < POLL_TIMEOUT_MS) {
    pumpRx();
    delay(1);
  }
  resp.ready = false;
  sendCmd(cmd, payload, plen);
  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    pumpRx();
    if (resp.ready) {
      if (resp.cmd == cmd || resp.cmd == yrm100::CMD_ERROR) return true;
      resp.ready = false;
    }
    delay(1);
  }
  return false;
}

// ========================== comandos do módulo ==============================
static bool getInfo(uint8_t which, char* out, size_t cap) {
  if (!request(yrm100::CMD_INFO, &which, 1) || resp.cmd != yrm100::CMD_INFO || resp.plen < 2) return false;
  size_t n = resp.plen - 1;  // payload[0] = tipo de informação; o resto é ASCII
  if (n > cap - 1) n = cap - 1;
  memcpy(out, resp.pl + 1, n);
  out[n] = '\0';
  return true;
}

static bool setPower(int dbm) {
  if (dbm < 15) dbm = 15;
  if (dbm > 26) dbm = 26;
  const uint16_t v = (uint16_t)(dbm * 100);  // unidade: 0,01 dBm
  const uint8_t pl[2] = {(uint8_t)(v >> 8), (uint8_t)(v & 0xFF)};
  const bool ok = request(yrm100::CMD_SET_POWER, pl, 2) && resp.cmd == yrm100::CMD_SET_POWER && resp.plen >= 1 &&
                  resp.pl[0] == 0x00;
  if (ok) powerDbm = dbm;
  return ok;
}

static bool getPower(float& dbm) {
  if (!request(yrm100::CMD_GET_POWER, nullptr, 0) || resp.cmd != yrm100::CMD_GET_POWER || resp.plen < 2) return false;
  dbm = ((resp.pl[0] << 8) | resp.pl[1]) / 100.0f;
  return true;
}

static bool setRegion(uint8_t region) {
  return request(yrm100::CMD_SET_REGION, &region, 1) && resp.cmd == yrm100::CMD_SET_REGION && resp.plen >= 1 &&
         resp.pl[0] == 0x00;
}

static bool disableIdleSleep() {
  const uint8_t zero = 0x00;  // 0 = sem sleep automático
  return request(yrm100::CMD_SET_IDLE, &zero, 1) && resp.cmd == yrm100::CMD_SET_IDLE;
}

static void printModuleInfo() {
  char s[48];
  if (getInfo(0x00, s, sizeof s)) say("  Hardware   : %s\n", s);
  if (getInfo(0x01, s, sizeof s)) say("  Software   : %s\n", s);
  if (getInfo(0x02, s, sizeof s)) say("  Fabricante : %s\n", s);
  float p;
  if (getPower(p)) say("  Potência RF: %.2f dBm\n", p);
}

// ====================== detecção do módulo / baud rate ======================
static void openRfidSerial(uint32_t baud) {
  RFID.end();
  RFID.setRxBufferSize(1024);
  RFID.begin(baud, SERIAL_8N1, RFID_RX_PIN, RFID_TX_PIN);
  currentBaud = baud;
  delay(20);
  while (RFID.available()) RFID.read();
  parser.reset();
}

static ProbeResult probeModule(int attempts = 3) {
  const uint32_t before = rxBytes;
  for (int i = 0; i < attempts; i++) {
    if (i > 0) {  // o módulo pode estar dormindo: qualquer byte o acorda (e é descartado por ele)
      RFID.write((uint8_t)0x00);
      RFID.flush();
      delay(500);
    }
    char s[48];
    if (getInfo(0x00, s, sizeof s)) return PROBE_OK;
  }
  return rxBytes > before ? PROBE_GARBAGE : PROBE_NO_BYTES;
}

static bool connectModule(bool scanBauds) {
  moduleOk = false;
  searching = true;
  diagHint = "";
  say("Procurando o módulo em %lu baud (RX=GPIO%d, TX=GPIO%d)...\n", (unsigned long)currentBaud, RFID_RX_PIN,
      RFID_TX_PIN);
  openRfidSerial(currentBaud);
  ProbeResult r = probeModule();
  if (r != PROBE_OK && scanBauds) {
    for (uint32_t baud : BAUD_CANDIDATES) {
      if (baud == currentBaud) continue;
      say("  sem resposta; tentando %lu baud...\n", (unsigned long)baud);
      openRfidSerial(baud);
      const ProbeResult rr = probeModule(2);
      if (rr == PROBE_OK) {
        r = PROBE_OK;
        break;
      }
      if (rr == PROBE_GARBAGE) r = PROBE_GARBAGE;
    }
  }
  searching = false;
  if (r == PROBE_OK) {
    moduleOk = true;
    say("Módulo respondeu a %lu baud.\n", (unsigned long)currentBaud);
    return true;
  }

  say("*** O módulo NÃO respondeu. ***\n");
  LOG(RFID, "modulo nao respondeu (%s)", r == PROBE_NO_BYTES ? "nenhum byte" : "bytes invalidos");
  if (r == PROBE_NO_BYTES) {
    diagHint = "Nenhum byte no RX: ver 5V, GND, EN e TX/RX";
    say("Nenhum byte chegou no RX. Confira, nesta ordem:\n");
    say("  1) Alimentação do módulo: VCC em 5V (3,7-5V) e GND comum com o ESP32.\n");
    say("  2) Pino EN do módulo em nível alto (>1,5V).\n");
    say("  3) TXD do módulo -> GPIO%d (RX do ESP32) e RXD do módulo <- GPIO%d (TX do ESP32).\n", RFID_RX_PIN,
        RFID_TX_PIN);
    say("     Se TX/RX estiverem trocados, inverta os fios (ou os #define).\n");
    say("  4) Os GPIOs usados são realmente os do seu conector? (ver README).\n");
  } else {
    diagHint = "Bytes invalidos: baud, ruido ou GND";
    say("Chegaram bytes, mas nenhum frame válido: baud errado, ruído ou GND sem referência comum.\n");
    say("Use 'd' (no Serial Monitor) para ver o dump hexadecimal bruto.\n");
  }
  return false;
}

static void configureModule() {
  say("Módulo:\n");
  printModuleInfo();
  say("  sleep automático desligado: %s\n", disableIdleSleep() ? "ok" : "sem resposta");
  say("  região %u: %s\n", (unsigned)RFID_REGION, setRegion(RFID_REGION) ? "ok" : "FALHOU");
  say("  potência %d dBm: %s\n", RFID_POWER_DBM, setPower(RFID_POWER_DBM) ? "ok" : "FALHOU");
  float p;
  if (getPower(p)) {
    say("  potência lida de volta: %.2f dBm\n", p);
    powerDbm = (int)(p + 0.5f);  // mostra (tela e #READY) o que o módulo REALMENTE usa
  }
  cart.cfg.autoRemover = CART_AUTO_REMOVER;
  cart.cfg.ausenciaMs = CART_AUSENCIA_MS;
  if (cart.cfg.autoRemover) say("  remocao automatica: %lu s sem leitura\n", (unsigned long)(cart.cfg.ausenciaMs / 1000));
  else say("  remocao automatica: desligada\n");
  echo("#CFG,%d,%lu\n", (int)cart.cfg.autoRemover, (unsigned long)cart.cfg.ausenciaMs);
  LOG(RFID, "configurado: baud %lu, regiao %u, potencia %d dBm", (unsigned long)currentBaud, (unsigned)RFID_REGION,
      powerDbm);
}

// ============================ polling de tags ===============================
static void startMulti() {
  const uint8_t pl[3] = {0x22, 0xFF, 0xFF};  // 65535 inventários seguidos
  sendCmd(yrm100::CMD_MULTI_POLL, pl, 3);
  lastPollMs = millis();  // (não mexe em lastFrameMs: senão o aviso de "módulo mudo" nunca dispararia)
  pollsSent++;
}

static void stopMulti() {
  sendCmd(yrm100::CMD_STOP_POLL);
  const uint32_t t0 = millis();
  while (millis() - t0 < 300) {  // esvazia o que ainda estiver chegando
    pumpRx();
    delay(1);
  }
  resp.ready = false;
  pollOutstanding = false;
}

static void doPolling() {
  const uint32_t now = millis();
  if (multiMode) {
    // re-arma se o módulo ficou em silêncio (terminou os 65535 ciclos ou foi resetado)
    if (now - lastFrameMs > 1500 && now - lastPollMs > 1500) startMulti();
    return;
  }
  if (pollOutstanding && now - lastPollMs > POLL_TIMEOUT_MS) pollOutstanding = false;
  if (!pollOutstanding && now - lastPollMs >= POLL_MIN_INTERVAL_MS) {
    sendCmd(yrm100::CMD_SINGLE_POLL);
    pollOutstanding = true;
    lastPollMs = now;
    pollsSent++;
  }
}

static void checkAbsent() {
  const uint32_t now = millis();
  for (auto& e : tags) {
    if (e.used && e.present && now - e.lastSeen > ABSENT_MS) {
      e.present = false;
      char epc[2 * yrm100::MAX_EPC + 1];
      epcToStr(e, epc, sizeof epc);
      usb("[-] TAG %s  saiu\n", epc);
      echo("#TAG-,%s,%lu,%d\n", epc, (unsigned long)e.reads, e.rssiMax);
      usb("    %lu leituras, RSSI máx %d dBm\n", (unsigned long)e.reads, e.rssiMax);
    }
  }
}

static void listTags() {
  const uint32_t now = millis();
  int present = 0;
  for (auto& e : tags)
    if (e.used && e.present) present++;
  usb("--- %d tag(s) presente(s) ---\n", present);
  for (auto& e : tags) {
    if (!e.used || !e.present) continue;
    char epc[2 * yrm100::MAX_EPC + 1];
    epcToStr(e, epc, sizeof epc);
    usb("  %s  RSSI %4d dBm (máx %d)  leituras %lu  há %lu ms\n", epc, e.rssi, e.rssiMax, (unsigned long)e.reads,
        (unsigned long)(now - e.lastSeen));
  }
}

static void printStats() {
  usb("--- estatísticas ---\n");
  usb("  baud %lu | modo %s | potência %d dBm\n", (unsigned long)currentBaud,
      multiMode ? "contínuo (multi-poll)" : "simples", powerDbm);
  usb("  bytes RX %lu | frames válidos %lu | leituras de tag %lu | 'sem tag' %lu | polls %lu\n",
      (unsigned long)rxBytes, (unsigned long)parser.goodFrames, (unsigned long)tagReads, (unsigned long)noTagFrames,
      (unsigned long)pollsSent);
  usb("  erros: checksum %lu | framing %lu | bytes de ruído %lu\n", (unsigned long)parser.badChecksum,
      (unsigned long)parser.badFraming, (unsigned long)parser.noiseBytes);
}
