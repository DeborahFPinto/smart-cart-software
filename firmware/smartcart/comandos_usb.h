// SmartCart - comandos pelo Serial Monitor (só quando o módulo NÃO está na UART0, ex.: bancada com RX=35/TX=22).
// Faz parte do sketch smartcart.ino: os .h são incluídos em ordem por ele e compilados como um arquivo só.
#pragma once

// ============================ comandos via USB ==============================
#if !RFID_ON_UART0
static void printHelp() {
  usb("Comandos: h ajuda | i info módulo | l lista tags | s estatísticas | v log de toda leitura\n");
  usb("          d dump hex bruto | p<dBm> potência (15-26) | r<n> região (2=US,3=EU)\n");
  usb("          m alterna inventário simples/contínuo | b refaz detecção de baud\n");
}

static void handleCommand(String line) {
  line.trim();
  if (!line.length()) return;
  const char c = line.charAt(0);
  const String arg = line.substring(1);
  const bool needIdle = (c == 'i' || c == 'p' || c == 'r');
  if (needIdle && multiMode) {
    say("Esse comando exige o modo simples; digite 'm' para sair do modo contínuo.\n");
    return;
  }
  switch (c) {
    case 'h': case '?': printHelp(); break;
    case 'i': printModuleInfo(); break;
    case 'l': listTags(); break;
    case 's': printStats(); break;
    case 'v': verbose = !verbose; say("log de toda leitura: %s\n", verbose ? "ligado" : "desligado"); break;
    case 'd': dumpRaw = !dumpRaw; rawFlush(); say("dump hex: %s\n", dumpRaw ? "ligado" : "desligado"); break;
    case 'p': {
      const int v = arg.toInt();
      if (v < 15 || v > 26) { say("Use p15 .. p26\n"); break; }
      say("potência %d dBm: %s\n", v, setPower(v) ? "ok" : "FALHOU");
      break;
    }
    case 'r': {
      const int v = arg.toInt();
      if (v < 1 || v > 6) { say("Use r2 (US) ou r3 (EU)\n"); break; }
      say("região %d: %s\n", v, setRegion((uint8_t)v) ? "ok" : "FALHOU");
      break;
    }
    case 'm':
      if (!multiMode) {
        multiMode = true;
        startMulti();
        say("modo contínuo (multi-poll) ligado\n");
      } else {
        stopMulti();
        multiMode = false;
        say("modo simples ligado\n");
      }
      break;
    case 'b':
      if (multiMode) { stopMulti(); multiMode = false; }
      if (connectModule(true)) configureModule();
      break;
    default: say("comando desconhecido: '%s' (h = ajuda)\n", line.c_str());
  }
}

static void handleUsb() {
  static String line;
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      handleCommand(line);
      line = "";
    } else if (line.length() < 32) {
      line += ch;
    }
  }
}
#endif  // !RFID_ON_UART0
