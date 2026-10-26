#!/usr/bin/env bash
# Compila o sketch no PC (shim de Arduino + LovyanGFX + módulo simulado) e roda todos os cenários
# nos dois modos de ligação:
#   uart0 = padrão do sketch (GPIO3/GPIO1, USB ocupado)    usb = GPIO35/GPIO22 (Serial Monitor livre)
# Gera também previews aproximados da tela (PNG) se o Python tiver o Pillow.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/yrm100_sim"
mkdir -p "$OUT"
FLAGS="-std=c++17 -Wall -Wextra -Wno-unused-function -Wno-format-security -I. -I../../yrm100_teste"
g++ $FLAGS sim_test.cpp -o "$OUT/sim_uart0"
g++ $FLAGS -DRFID_RX_PIN=35 -DRFID_TX_PIN=22 sim_test.cpp -o "$OUT/sim_usb"
rc=0
for mode in uart0 usb; do
  for n in 1 2 3 4 5 6; do
    "$OUT/sim_$mode" $n "$OUT/$mode$n" > "$OUT/$mode.$n.log" 2>&1 || rc=1
    printf "%-6s " "$mode"; tail -n 1 "$OUT/$mode.$n.log"
  done
done
if python3 -c "import PIL" 2>/dev/null; then
  for f in "$OUT"/uart0*_*.json; do python3 render_preview.py "$f" "${f%.json}.png" >/dev/null; done
fi
echo "logs e imagens em $OUT"
exit $rc
