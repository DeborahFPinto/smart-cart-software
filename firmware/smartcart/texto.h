// texto.h
// Texto para a tela (C++ puro, sem Arduino -> testável no PC). As fontes da tela só têm ASCII:
// foldAscii converte UTF-8 em ASCII tirando os acentos ("Feijão" -> "Feijao"). Usado pelo log da tela (lcd_ui.h)
// e pelos nomes do catálogo (catalogo.h).
#pragma once

#include <stddef.h>
#include <stdint.h>

// Letra sem acento para um caractere de 2 bytes do bloco Latin-1 (C3 xx), ou 0 se não for letra conhecida.
static inline char letraSemAcento(uint8_t d) {
  static const char tabela[64] = {
      // 0x80..0x9F: À Á Â Ã Ä Å Æ Ç È É Ê Ë Ì Í Î Ï Ð Ñ Ò Ó Ô Õ Ö × Ø Ù Ú Û Ü Ý Þ ß
      'A', 'A', 'A', 'A', 'A', 'A', 'A', 'C', 'E', 'E', 'E', 'E', 'I', 'I', 'I', 'I',
      'D', 'N', 'O', 'O', 'O', 'O', 'O', 'x', 'O', 'U', 'U', 'U', 'U', 'Y', 0, 's',
      // 0xA0..0xBF: à á â ã ä å æ ç è é ê ë ì í î ï ð ñ ò ó ô õ ö ÷ ø ù ú û ü ý þ ÿ
      'a', 'a', 'a', 'a', 'a', 'a', 'a', 'c', 'e', 'e', 'e', 'e', 'i', 'i', 'i', 'i',
      'd', 'n', 'o', 'o', 'o', 'o', 'o', 0, 'o', 'u', 'u', 'u', 'u', 'y', 0, 'y'};
  return (d >= 0x80 && d <= 0xBF) ? tabela[d - 0x80] : 0;
}

// Converte UTF-8 para ASCII imprimível. Letras acentuadas perdem o acento; outros caracteres não ASCII viram '-';
// caracteres de controle (exceto '\n') viram espaço. Sempre termina a saída com '\0'.
static inline void foldAscii(const char* in, char* out, size_t cap) {
  if (!cap) return;
  size_t o = 0;
  for (size_t i = 0; in[i] && o + 1 < cap;) {
    const uint8_t c = (uint8_t)in[i];
    if (c < 0x80) {
      out[o++] = (c == '\n' || c >= 0x20) && c != 0x7F ? (char)c : ' ';
      i++;
    } else if (c == 0xC3 && in[i + 1]) {
      const char r = letraSemAcento((uint8_t)in[i + 1]);
      out[o++] = r ? r : '-';
      i += 2;
    } else {  // outro caractere multibyte: pula a sequência inteira
      size_t n = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
      while (n > 1 && in[i + 1]) {  // não passa do fim se a sequência estiver cortada
        i++;
        n--;
      }
      i++;
      out[o++] = '-';
    }
  }
  out[o] = '\0';
}
