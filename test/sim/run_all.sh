#!/usr/bin/env bash
# Compila o sketch no PC (shim de Arduino + LovyanGFX + módulo simulado) e roda todos os cenários
# nos dois modos de ligação:
#   uart0 = padrão do sketch (GPIO3/GPIO1, USB ocupado)    usb = GPIO35/GPIO22 (Serial Monitor livre)
# Roda também os testes do protocolo, da lógica do carrinho, do catálogo e da API (parte sem Wi-Fi).
# Gera previews aproximados da tela (PNG) se o Python tiver o Pillow.
# Compilador: CXX (padrão g++). No Windows sem g++:  CXX="python -m ziglang c++" bash test/sim/run_all.sh
set -e
cd "$(dirname "$0")"
CXX="${CXX:-g++}"
OUT="${TMPDIR:-/tmp}/yrm100_sim"
mkdir -p "$OUT"
FLAGS="-std=c++17 -Wall -Wextra -Wno-unused-function -Wno-format-security -I. -I../../firmware/smartcart"
# Os cenários contam com a remoção automática em 7 s (fixo aqui, para não depender do padrão do sketch).
FLAGS="$FLAGS -DCART_AUSENCIA_MS=7000 -DCART_AUTO_REMOVER=1"
# Rede de mentira (o cenário injeta as respostas) e períodos curtos: catálogo/status a cada 20 s, nova tentativa em 5 s.
FLAGS="$FLAGS -DUSE_REDE=2 -DREDE_CATALOGO_MS=20000 -DREDE_STATUS_MS=20000 -DREDE_REPETIR_MS=5000"
$CXX -std=c++17 -Wall -Wextra -I../../firmware/smartcart ../host_test.cpp -o "$OUT/host_test"
$CXX -std=c++17 -Wall -Wextra -I../../firmware/smartcart ../carrinho_test.cpp -o "$OUT/carrinho_test"
$CXX -std=c++17 -Wall -Wextra -I../../firmware/smartcart ../catalogo_test.cpp -o "$OUT/catalogo_test"
$CXX -std=c++17 -Wall -Wextra -I../../firmware/smartcart ../api_test.cpp -o "$OUT/api_test"
$CXX -std=c++17 -Wall -Wextra -I../../firmware/smartcart ../pagamento_test.cpp -o "$OUT/pagamento_test"
$CXX $FLAGS sim_test.cpp -o "$OUT/sim_uart0"
$CXX $FLAGS -DRFID_RX_PIN=35 -DRFID_TX_PIN=22 sim_test.cpp -o "$OUT/sim_usb"
rc=0
"$OUT/host_test" > "$OUT/host_test.log" 2>&1 || rc=1
printf "%-6s " "proto"; tail -n 1 "$OUT/host_test.log"
"$OUT/carrinho_test" > "$OUT/carrinho_test.log" 2>&1 || rc=1
printf "%-6s " "cart"; tail -n 1 "$OUT/carrinho_test.log"
"$OUT/catalogo_test" > "$OUT/catalogo_test.log" 2>&1 || rc=1
printf "%-6s " "catal"; tail -n 1 "$OUT/catalogo_test.log"
"$OUT/api_test" > "$OUT/api_test.log" 2>&1 || rc=1
printf "%-6s " "api"; tail -n 1 "$OUT/api_test.log"
"$OUT/pagamento_test" > "$OUT/pagamento_test.log" 2>&1 || rc=1
printf "%-6s " "pagam"; tail -n 1 "$OUT/pagamento_test.log"
for mode in uart0 usb; do
  for n in 1 2 3 4 5 6 7 8 9 10 11 12 13 14; do
    "$OUT/sim_$mode" $n "$OUT/$mode$n" > "$OUT/$mode.$n.log" 2>&1 || rc=1
    printf "%-6s " "$mode"; tail -n 1 "$OUT/$mode.$n.log"
  done
done
if python3 -c "import PIL" 2>/dev/null; then
  for f in "$OUT"/uart0*_*.json; do python3 render_preview.py "$f" "${f%.json}.png" >/dev/null; done
fi
echo "logs e imagens em $OUT"
exit $rc
