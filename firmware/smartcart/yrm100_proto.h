// yrm100_proto.h
// Protocolo serial dos módulos UHF RFID YRM100 / M100 (MagicRF / Invelion).
// C++ puro (sem dependência de Arduino) -> pode ser testado no PC (ver test/host_test.cpp).
//
// Formato do frame (todos os campos em bytes):
//   BB | tipo | cmd | PL_hi | PL_lo | payload[PL] | checksum | 7E
//   tipo: 00 = comando (host->módulo), 01 = resposta, 02 = notificação (ex.: tag lida)
//   checksum = soma dos bytes de "tipo" até o último byte do payload, módulo 256
//
// Referências usadas: "Communication user Protocol V2.1" (MagicRF M100/QM100),
// repositórios yrm100lib, uhf_rfid (Flipper), rfid-m100 e YRM100_UHF_Toolkit.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace yrm100 {

constexpr uint8_t HEADER = 0xBB;
constexpr uint8_t END = 0x7E;

enum FrameType : uint8_t {
  TYPE_COMMAND = 0x00,
  TYPE_RESPONSE = 0x01,
  TYPE_NOTICE = 0x02,
};

enum Cmd : uint8_t {
  CMD_INFO = 0x03,         // payload: 0x00 hardware, 0x01 software, 0x02 fabricante
  CMD_SET_REGION = 0x07,   // payload: 1 byte (ver Region)
  CMD_GET_REGION = 0x08,
  CMD_SET_IDLE = 0x1D,     // minutos até dormir (0 = nunca)
  CMD_SINGLE_POLL = 0x22,  // 1 inventário
  CMD_MULTI_POLL = 0x27,   // payload: 22 | n_hi | n_lo  (n inventários seguidos)
  CMD_STOP_POLL = 0x28,
  CMD_SET_POWER = 0xB6,    // payload: potência em centésimos de dBm (2000 = 20 dBm)
  CMD_GET_POWER = 0xB7,
  CMD_ERROR = 0xFF,        // resposta de falha: payload[0] = código de erro
};

enum Region : uint8_t {
  REGION_CHINA900 = 0x01,  // 920.125-924.875 MHz
  REGION_US = 0x02,        // 902.25-927.75 MHz
  REGION_EU = 0x03,        // 865.1-867.9 MHz
  REGION_CHINA800 = 0x04,  // 840.125-844.875 MHz
  REGION_KOREA = 0x06,     // 917.1-923.3 MHz
};

constexpr uint8_t ERR_NO_TAG = 0x15;  // inventário sem resposta de tag (normal quando não há tag)

constexpr size_t MAX_FRAME = 128;     // tamanho máximo aceito de um frame completo
constexpr size_t MAX_EPC = 62;        // maior EPC aceito (bytes)

// ---------------------------------------------------------------------------
// Checksum / construção de comandos
// ---------------------------------------------------------------------------

// Soma módulo 256 de p[0..n-1]. Para um frame, passar o ponteiro para o byte "tipo".
inline uint8_t checksum(const uint8_t* p, size_t n) {
  uint8_t s = 0;
  for (size_t i = 0; i < n; i++) s = (uint8_t)(s + p[i]);
  return s;
}

// Monta um comando completo em out. Retorna o tamanho, ou 0 se não couber.
inline size_t buildCommand(uint8_t cmd, const uint8_t* payload, uint16_t plen,
                           uint8_t* out, size_t outCap) {
  const size_t total = (size_t)plen + 7;
  if (total > outCap) return 0;
  out[0] = HEADER;
  out[1] = TYPE_COMMAND;
  out[2] = cmd;
  out[3] = (uint8_t)(plen >> 8);
  out[4] = (uint8_t)(plen & 0xFF);
  if (plen && payload) memcpy(out + 5, payload, plen);
  out[5 + plen] = checksum(out + 1, 4 + (size_t)plen);
  out[6 + plen] = END;
  return total;
}

// ---------------------------------------------------------------------------
// Parser em fluxo (byte a byte) com re-sincronização
// ---------------------------------------------------------------------------

struct Frame {
  uint8_t type = 0;
  uint8_t cmd = 0;
  uint16_t plen = 0;
  const uint8_t* payload = nullptr;  // válido até a próxima chamada de feed()/next()
};

class Parser {
 public:
  // Empurra 1 byte. Retorna true se um frame válido ficou disponível em frame().
  // Se ainda houver bytes pendentes no buffer, chame next() em loop depois.
  bool feed(uint8_t b) {
    if (len_ >= sizeof(buf_)) shift(1);  // proteção (não deve ocorrer)
    buf_[len_++] = b;
    return extract();
  }

  // Tenta extrair outro frame já completo que sobrou no buffer (após re-sincronização).
  bool next() { return extract(); }

  const Frame& frame() const { return frame_; }

  size_t pending() const { return len_; }  // bytes aguardando completar um frame
  void reset() { len_ = 0; }

  // Contadores de diagnóstico
  uint32_t noiseBytes = 0;     // bytes descartados antes de um 0xBB
  uint32_t badChecksum = 0;    // frames com checksum errado
  uint32_t badFraming = 0;     // frames sem 0x7E no lugar certo / tamanho absurdo
  uint32_t goodFrames = 0;

 private:
  void shift(size_t n) {
    if (n >= len_) {
      len_ = 0;
      return;
    }
    memmove(buf_, buf_ + n, len_ - n);
    len_ -= n;
  }

  bool extract() {
    for (;;) {
      // 1) sincroniza no próximo 0xBB
      size_t skip = 0;
      while (skip < len_ && buf_[skip] != HEADER) skip++;
      if (skip) {
        noiseBytes += (uint32_t)skip;
        shift(skip);
      }
      if (len_ < 5) return false;

      // 2) tamanho total esperado
      const uint16_t pl = (uint16_t)((buf_[3] << 8) | buf_[4]);
      const size_t total = (size_t)pl + 7;
      if (total > MAX_FRAME) {  // PL absurdo -> esse BB era lixo
        badFraming++;
        shift(1);
        continue;
      }
      if (len_ < total) return false;  // ainda incompleto

      // 3) valida fim e checksum
      if (buf_[total - 1] != END) {
        badFraming++;
        shift(1);
        continue;
      }
      if (buf_[total - 2] != checksum(buf_ + 1, total - 3)) {
        badChecksum++;
        shift(1);
        continue;
      }

      // 4) frame válido: copia para out_ (o buffer será deslocado)
      memcpy(out_, buf_, total);
      frame_.type = out_[1];
      frame_.cmd = out_[2];
      frame_.plen = pl;
      frame_.payload = out_ + 5;
      shift(total);
      goodFrames++;
      return true;
    }
  }

  uint8_t buf_[MAX_FRAME] = {0};
  uint8_t out_[MAX_FRAME] = {0};
  size_t len_ = 0;
  Frame frame_;
};

// ---------------------------------------------------------------------------
// Interpretação dos frames
// ---------------------------------------------------------------------------

struct Tag {
  int8_t rssi = 0;       // dBm (complemento de dois; ex.: 0xC9 = -55 dBm)
  uint16_t pc = 0;       // Protocol Control
  uint8_t epc[MAX_EPC] = {0};
  uint8_t epcLen = 0;
  uint16_t crc = 0;
};

// Notificação de tag: BB 02 22 | PL | RSSI | PC(2) | EPC(PL-5) | CRC(2) | cs | 7E
inline bool parseTagNotice(const Frame& f, Tag& t) {
  if (f.type != TYPE_NOTICE || f.cmd != CMD_SINGLE_POLL) return false;
  if (f.plen < 6) return false;  // RSSI + PC + >=1 byte de EPC + CRC
  const size_t epcLen = (size_t)f.plen - 5;
  if (epcLen > MAX_EPC) return false;
  t.rssi = (int8_t)f.payload[0];
  t.pc = (uint16_t)((f.payload[1] << 8) | f.payload[2]);
  memcpy(t.epc, f.payload + 3, epcLen);
  t.epcLen = (uint8_t)epcLen;
  t.crc = (uint16_t)((f.payload[3 + epcLen] << 8) | f.payload[4 + epcLen]);
  return true;
}

// "Nenhuma tag respondeu": BB 01 FF 00 01 15 16 7E
inline bool isNoTag(const Frame& f) {
  return f.type == TYPE_RESPONSE && f.cmd == CMD_ERROR && f.plen == 1 &&
         f.payload[0] == ERR_NO_TAG;
}

// ---------------------------------------------------------------------------
// Utilitários
// ---------------------------------------------------------------------------

// Escreve "E2 00 ..." (sep != 0) ou "E200..." (sep == 0) em out. Retorna o nº de chars (sem '\0').
inline size_t toHex(const uint8_t* p, size_t n, char* out, size_t outCap, char sep = 0) {
  static const char* H = "0123456789ABCDEF";
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    const size_t need = 2 + ((sep && i + 1 < n) ? 1 : 0);
    if (o + need + 1 > outCap) break;
    out[o++] = H[p[i] >> 4];
    out[o++] = H[p[i] & 0x0F];
    if (sep && i + 1 < n) out[o++] = sep;
  }
  if (outCap) out[o] = '\0';
  return o;
}

}  // namespace yrm100
