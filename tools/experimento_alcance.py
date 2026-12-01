#!/usr/bin/env python3
"""Lê o firmware de diagnóstico de alcance (RFID_EXPERIMENTO 1) e compara as configurações.

Deixe as tags PARADAS (ex.: uma a 20 cm, uma a 40 cm, uma a 70 cm, de frente para a antena) e rode:
    python tools/experimento_alcance.py --porta COM16 --segundos 240 --log medicoes/alcance.log
No fim mostra, por configuração e por tag, leituras por segundo e RSSI máx/médio (somando os ciclos).
"""
import argparse
import os
import re
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capturar_tags import Porta  # noqa: E402

LINHA = re.compile(rb"#(INFO|RSP|EXPCFG|EXPT|EXP|READY|CFG),([^\n]*)\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", default="COM16")
    ap.add_argument("--segundos", type=float, default=240)
    ap.add_argument("--log", default="alcance.log")
    ap.add_argument("--reset", action="store_true", help="reinicia o ESP (RTS) para pegar as medições do boot")
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    porta = Porta(args.porta)
    if args.reset and hasattr(porta, "_s"):  # pyserial: DTR=0 (IO0 alto) + pulso no RTS (EN) = reset normal
        porta._s.dtr = False
        porta._s.rts = True
        time.sleep(0.15)
        porta._s.rts = False
    t0 = time.time()
    buf = b""
    linhas = []
    por_cfg_tag = defaultdict(lambda: [0, -999, 0])  # (cfg, epc) -> [leituras, máx, soma x10]
    ms_por_cfg = defaultdict(int)
    ordem = []
    tags = set()
    print(f"Escutando {args.porta} por {args.segundos:.0f} s...")
    try:
        while time.time() - t0 < args.segundos:
            buf += porta.read()
            ultimo = 0
            for m in LINHA.finditer(buf):
                ultimo = m.end()
                tipo, resto = m.group(1).decode(), m.group(2).decode(errors="replace")
                linhas.append(f"{time.time() - t0:7.1f} #{tipo},{resto}")
                c = resto.split(",")
                if tipo == "EXPT":
                    _, cfg, epc, n, mx, med10 = c[:6]
                    r = por_cfg_tag[(cfg, epc)]
                    r[0] += int(n)
                    r[1] = max(r[1], int(mx))
                    r[2] += int(med10) * int(n)
                    tags.add(epc)
                elif tipo == "EXP":
                    _, cfg, n, nt, ms = c[:5]
                    ms_por_cfg[cfg] += int(ms)
                    if cfg not in ordem:
                        ordem.append(cfg)
                    print(f"  ciclo {c[0]}  {cfg:13s} {int(n):5d} leituras  {nt} tag(s)", flush=True)
                elif tipo in ("INFO", "RSP", "EXPCFG"):
                    print(f"  #{tipo},{resto}", flush=True)
            buf = buf[ultimo:] if ultimo else buf[-400:]
    except KeyboardInterrupt:
        pass
    finally:
        porta.close()
    with open(args.log, "w", encoding="utf-8") as f:
        f.write("\n".join(linhas) + "\n")

    print(f"\nResumo (log em {args.log}): leituras/s  |  RSSI máx / médio (dBm)")
    tags = sorted(tags)
    print("  config         " + "".join(f"  ...{e[-6:]:>18s}" for e in tags))
    for cfg in ordem:
        seg = ms_por_cfg[cfg] / 1000 or 1
        cel = []
        for e in tags:
            n, mx, s10 = por_cfg_tag.get((cfg, e), [0, -999, 0])
            cel.append(f"{n / seg:6.1f}/s {mx:4d}/{s10 / n / 10:6.1f}" if n else f"{'-':>22s}")
        print(f"  {cfg:13s}" + "".join(f"  {x:>22s}" for x in cel))


if __name__ == "__main__":
    main()
