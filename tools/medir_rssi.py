#!/usr/bin/env python3
"""Mede o RSSI de cada leitura de tag (linhas "#R,<EPC>,<RSSI>" do sketch, com RFID_ECHO_READS = 1).

Mostra um resumo por segundo (leituras e RSSI máx/médio de cada tag), grava todas as leituras num CSV
e, no fim, a distribuição de RSSI por tag. Serve para escolher o limiar que separa "produto passando
perto da antena" de "produto parado mais longe" (ex.: já dentro do cesto).

Uso:
    python3 tools/medir_rssi.py --segundos 120 --csv leituras.csv
"""
import argparse
import csv
import os
import re
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capturar_tags import Porta  # noqa: E402  (mesma abertura de porta, sem reiniciar o ESP32)

READ_RE = re.compile(rb"#R,([0-9A-F]+),(-?\d+)\n")
FAIXAS = [(-45, "≥ -45"), (-55, "-45..-55"), (-65, "-55..-65"), (-75, "-65..-75"), (-200, "< -75")]


def faixa(rssi):
    for lim, nome in FAIXAS:
        if rssi >= lim:
            return nome
    return FAIXAS[-1][1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", default="/dev/ttyUSB0")
    ap.add_argument("--segundos", type=float, default=120)
    ap.add_argument("--csv", default="leituras.csv")
    args = ap.parse_args()

    porta = Porta(args.porta)
    t0 = time.time()
    buf = b""
    todas = []  # (t, epc, rssi)
    seg = defaultdict(list)  # epc -> rssi do segundo atual
    seg_atual = 0
    print(f"Medindo por {args.segundos:.0f} s (t = segundos desde o início)...")
    try:
        while time.time() - t0 < args.segundos:
            buf += porta.read()
            ultimo = 0
            for m in READ_RE.finditer(buf):
                ultimo = m.end()
                t = time.time() - t0
                epc, rssi = m.group(1).decode(), int(m.group(2))
                todas.append((t, epc, rssi))
                s = int(t)
                if s != seg_atual:
                    imprimir_segundo(seg_atual, seg)
                    seg.clear()
                    seg_atual = s
                seg[epc].append(rssi)
            buf = buf[ultimo:] if ultimo else buf[-200:]
    except KeyboardInterrupt:
        pass
    finally:
        porta.close()
    imprimir_segundo(seg_atual, seg)

    with open(args.csv, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["t_s", "epc", "rssi_dbm"])
        w.writerows((f"{t:.3f}", e, r) for t, e, r in todas)

    print(f"\n{len(todas)} leituras gravadas em {args.csv}\n")
    print("Distribuição de RSSI por tag (nº de leituras por faixa, dBm):")
    por_tag = defaultdict(list)
    for _, e, r in todas:
        por_tag[e].append(r)
    cab = "  EPC (final)   total   máx  " + "  ".join(f"{n:>9}" for _, n in FAIXAS)
    print(cab)
    for e, rs in sorted(por_tag.items(), key=lambda kv: -len(kv[1])):
        cont = defaultdict(int)
        for r in rs:
            cont[faixa(r)] += 1
        print(f"  …{e[-10:]}  {len(rs):6d}  {max(rs):4d}  " + "  ".join(f"{cont[n]:>9}" for _, n in FAIXAS))


def imprimir_segundo(s, seg):
    if not seg:
        return
    partes = [f"…{e[-6:]}: {len(r):2d}x máx {max(r):4d} méd {sum(r) / len(r):6.1f}" for e, r in sorted(seg.items())]
    print(f"t={s:4d}s  " + " | ".join(partes))


if __name__ == "__main__":
    main()
