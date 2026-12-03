// Teste de PC (sem hardware) do protocolo YRM100.
// Compilar e rodar:
//   g++ -std=c++17 -Wall -Wextra -I../firmware/smartcart host_test.cpp -o host_test && ./host_test
#include <cstdio>
#include <cstring>
#include <vector>

#include "yrm100_proto.h"

using namespace yrm100;

static int failures = 0;
#define CHECK(cond)                                                      \
  do {                                                                   \
    if (!(cond)) {                                                       \
      printf("  FALHOU: %s (linha %d)\n", #cond, __LINE__);              \
      failures++;                                                        \
    }                                                                    \
  } while (0)

static void printHex(const char* label, const uint8_t* p, size_t n) {
  char s[512];
  toHex(p, n, s, sizeof s, ' ');
  printf("  %s: %s\n", label, s);
}

// Alimenta o parser e coleta os frames válidos
struct Collected {
  struct F { uint8_t type, cmd; std::vector<uint8_t> pl; };
  std::vector<F> frames;
};
static Collected run(Parser& p, const std::vector<uint8_t>& bytes) {
  Collected c;
  auto grab = [&]() {
    const Frame& f = p.frame();
    c.frames.push_back({f.type, f.cmd, std::vector<uint8_t>(f.payload, f.payload + f.plen)});
  };
  for (uint8_t b : bytes) {
    if (p.feed(b)) grab();
    while (p.next()) grab();
  }
  return c;
}

static bool sameCmd(uint8_t cmd, std::vector<uint8_t> pl, std::vector<uint8_t> expected) {
  uint8_t out[64];
  size_t n = buildCommand(cmd, pl.data(), (uint16_t)pl.size(), out, sizeof out);
  if (n != expected.size() || memcmp(out, expected.data(), n) != 0) {
    printHex("gerado  ", out, n);
    printHex("esperado", expected.data(), expected.size());
    return false;
  }
  return true;
}

int main() {
  printf("1) Comandos gerados == bytes do manual / repositórios\n");
  CHECK(sameCmd(CMD_SINGLE_POLL, {}, {0xBB, 0x00, 0x22, 0x00, 0x00, 0x22, 0x7E}));
  CHECK(sameCmd(CMD_MULTI_POLL, {0x22, 0xFF, 0xFF}, {0xBB, 0x00, 0x27, 0x00, 0x03, 0x22, 0xFF, 0xFF, 0x4A, 0x7E}));
  CHECK(sameCmd(CMD_STOP_POLL, {}, {0xBB, 0x00, 0x28, 0x00, 0x00, 0x28, 0x7E}));
  CHECK(sameCmd(CMD_INFO, {0x00}, {0xBB, 0x00, 0x03, 0x00, 0x01, 0x00, 0x04, 0x7E}));
  CHECK(sameCmd(CMD_INFO, {0x01}, {0xBB, 0x00, 0x03, 0x00, 0x01, 0x01, 0x05, 0x7E}));
  CHECK(sameCmd(CMD_INFO, {0x02}, {0xBB, 0x00, 0x03, 0x00, 0x01, 0x02, 0x06, 0x7E}));
  CHECK(sameCmd(CMD_GET_POWER, {}, {0xBB, 0x00, 0xB7, 0x00, 0x00, 0xB7, 0x7E}));
  CHECK(sameCmd(CMD_SET_POWER, {0x07, 0xD0}, {0xBB, 0x00, 0xB6, 0x00, 0x02, 0x07, 0xD0, 0x8F, 0x7E}));  // 20 dBm
  CHECK(sameCmd(CMD_SET_POWER, {0x0A, 0x28}, {0xBB, 0x00, 0xB6, 0x00, 0x02, 0x0A, 0x28, 0xEA, 0x7E}));  // 26 dBm
  CHECK(sameCmd(CMD_SET_REGION, {REGION_US}, {0xBB, 0x00, 0x07, 0x00, 0x01, 0x02, 0x0A, 0x7E}));
  CHECK(sameCmd(CMD_SET_REGION, {REGION_EU}, {0xBB, 0x00, 0x07, 0x00, 0x01, 0x03, 0x0B, 0x7E}));
  CHECK(sameCmd(CMD_SET_IDLE, {0x02}, {0xBB, 0x00, 0x1D, 0x00, 0x01, 0x02, 0x20, 0x7E}));
  CHECK(sameCmd(CMD_SET_IDLE, {0x00}, {0xBB, 0x00, 0x1D, 0x00, 0x01, 0x00, 0x1E, 0x7E}));

  printf("2) Frame de tag do manual (leitura única)\n");
  {
    // BB 02 22 00 11 | C9 | 34 00 | E2 00 10 71 00 00 52 9B 09 40 B4 02 | 16 3D | cs 7E
    // (checksum calculado a partir dos bytes; o exemplo do manual usa valores variados)
    std::vector<uint8_t> body = {0x02, 0x22, 0x00, 0x11, 0xC9, 0x34, 0x00, 0xE2, 0x00, 0x10, 0x71, 0x00,
                                 0x00, 0x52, 0x9B, 0x09, 0x40, 0xB4, 0x02, 0x16, 0x3D};
    std::vector<uint8_t> fr = {0xBB};
    fr.insert(fr.end(), body.begin(), body.end());
    fr.push_back(checksum(body.data(), body.size()));
    fr.push_back(0x7E);
    Parser p;
    auto c = run(p, fr);
    CHECK(c.frames.size() == 1);
    if (c.frames.size() == 1) {
      Frame f{c.frames[0].type, c.frames[0].cmd, (uint16_t)c.frames[0].pl.size(), c.frames[0].pl.data()};
      Tag t;
      CHECK(parseTagNotice(f, t));
      CHECK(t.rssi == -55);  // 0xC9 = -55 dBm, igual ao exemplo do protocolo
      CHECK(t.pc == 0x3400);
      CHECK(t.epcLen == 12);
      CHECK(t.crc == 0x163D);
      char s[64];
      toHex(t.epc, t.epcLen, s, sizeof s);
      CHECK(strcmp(s, "E20010710000529B0940B402") == 0);
      printf("  EPC=%s RSSI=%d dBm\n", s, t.rssi);
    }
  }

  printf("3) Frames literais do arquivo 'Quick use of protocol commands' (checksum do fabricante)\n");
  {
    // Esses exemplos vêm do documento do fabricante; se o checksum não bater, o parser os rejeita.
    // Aqui o objetivo é descobrir se os exemplos do documento são consistentes.
    std::vector<std::vector<uint8_t>> exemplos = {
        {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x16, 0x7E},                    // sem tag
        {0xBB, 0x01, 0x28, 0x00, 0x01, 0x00, 0x2A, 0x7E},                    // fim do multi-poll
        {0xBB, 0x01, 0xB6, 0x00, 0x01, 0x00, 0xB8, 0x7E},                    // set power ok
        {0xBB, 0x01, 0x07, 0x00, 0x01, 0x00, 0x09, 0x7E},                    // set region ok
        {0xBB, 0x01, 0x0C, 0x00, 0x01, 0x00, 0x0E, 0x7E},                    // select ok
    };
    for (auto& e : exemplos) {
      Parser p;
      auto c = run(p, e);
      CHECK(c.frames.size() == 1);
    }
    // sem-tag
    Parser p;
    auto c = run(p, exemplos[0]);
    if (c.frames.size() == 1) {
      Frame f{c.frames[0].type, c.frames[0].cmd, (uint16_t)c.frames[0].pl.size(), c.frames[0].pl.data()};
      CHECK(isNoTag(f));
    }
  }

  printf("4) Ruído antes, frames colados, bytes picados\n");
  {
    std::vector<uint8_t> noTag = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x16, 0x7E};
    std::vector<uint8_t> stream = {0x00, 0xFF, 0x12};  // lixo
    stream.insert(stream.end(), noTag.begin(), noTag.end());
    stream.insert(stream.end(), noTag.begin(), noTag.end());  // dois colados
    Parser p;
    auto c = run(p, stream);
    CHECK(c.frames.size() == 2);
    CHECK(p.noiseBytes == 3);
  }

  printf("5) Checksum errado seguido de frame bom (re-sincronização)\n");
  {
    std::vector<uint8_t> ruim = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x99, 0x7E};  // cs errado
    std::vector<uint8_t> bom = {0xBB, 0x01, 0x28, 0x00, 0x01, 0x00, 0x2A, 0x7E};
    std::vector<uint8_t> stream = ruim;
    stream.insert(stream.end(), bom.begin(), bom.end());
    Parser p;
    auto c = run(p, stream);
    CHECK(c.frames.size() == 1);
    CHECK(c.frames.size() == 1 && c.frames[0].cmd == 0x28);
    CHECK(p.badChecksum == 1);
  }

  printf("6) Falso 0xBB com tamanho absurdo no meio do ruído\n");
  {
    std::vector<uint8_t> bom = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x16, 0x7E};
    std::vector<uint8_t> stream = {0xBB, 0x02, 0x22, 0xFF, 0xFF};  // PL = 65535
    stream.insert(stream.end(), bom.begin(), bom.end());
    Parser p;
    auto c = run(p, stream);
    CHECK(c.frames.size() == 1);
    CHECK(p.badFraming >= 1);
  }

  printf("7) Falso 0xBB com tamanho plausível engolindo o frame real (recuperação via next())\n");
  {
    // 0xBB solto + PL pequeno forma um "frame" falso que consome bytes do frame real.
    std::vector<uint8_t> bom = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x16, 0x7E};
    std::vector<uint8_t> stream = {0xBB, 0x00, 0x00, 0x00, 0x02};  // PL=2 -> espera 9 bytes
    stream.insert(stream.end(), bom.begin(), bom.end());
    stream.insert(stream.end(), bom.begin(), bom.end());
    Parser p;
    auto c = run(p, stream);
    CHECK(c.frames.size() == 2);
  }

  printf("8) Frame com PL = 0 e comprimentos de EPC diferentes (EPC de 16 bytes)\n");
  {
    std::vector<uint8_t> body = {0x02, 0x22, 0x00, 21, 0xC0, 0x34, 0x00};
    for (int i = 0; i < 16; i++) body.push_back((uint8_t)(0xA0 + i));
    body.push_back(0x12);
    body.push_back(0x34);
    std::vector<uint8_t> fr = {0xBB};
    fr.insert(fr.end(), body.begin(), body.end());
    fr.push_back(checksum(body.data(), body.size()));
    fr.push_back(0x7E);
    Parser p;
    auto c = run(p, fr);
    CHECK(c.frames.size() == 1);
    if (c.frames.size() == 1) {
      Frame f{c.frames[0].type, c.frames[0].cmd, (uint16_t)c.frames[0].pl.size(), c.frames[0].pl.data()};
      Tag t;
      CHECK(parseTagNotice(f, t));
      CHECK(t.epcLen == 16);
      CHECK(t.rssi == -64);
    }
  }

  printf("\n%s (%d falha(s))\n", failures ? "REPROVADO" : "TUDO OK", failures);
  return failures ? 1 : 0;
}
