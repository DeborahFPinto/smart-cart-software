#!/usr/bin/env python3
"""Escolhe o tempo da remoção automática (CART_AUSENCIA_MS) a partir de uma gravação de leituras.

A remoção automática tira do carrinho uma tag que fica T segundos sem ser lida. Como a leitura é intermitente,
um produto PARADO no cesto também tem "buracos" sem leitura; cada buraco >= T vira uma remoção falsa (o item
some da tela e volta na leitura seguinte). Este script mede esses buracos e simula vários T de uma vez.

Como gravar (produtos PARADOS no cesto, sem tirar nenhum, de preferência alguns minutos):
    python tools/medir_rssi.py --porta COM16 --segundos 300 --csv medicoes/cesto_parado.csv
Depois:
    python tools/analisar_lacunas.py medicoes/cesto_parado.csv
    python tools/analisar_lacunas.py medicoes/cesto_parado.csv --tempos 3 5 7 10 15

Aceita os CSVs de medir_rssi.py e monitor_carrinho.py (colunas t_s, epc, rssi_dbm).
"""
import argparse
import csv
import sys
from collections import defaultdict


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--tempos", type=float, nargs="+", default=[3, 5, 7, 10])
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # console do Windows

    for caminho in args.csv:
        por_tag = defaultdict(list)
        with open(caminho, encoding="utf-8") as f:
            for linha in csv.DictReader(f):
                por_tag[linha["epc"]].append(float(linha["t_s"]))
        if not por_tag:
            print(f"{caminho}: sem leituras")
            continue
        inicio = min(min(v) for v in por_tag.values())
        fim = max(max(v) for v in por_tag.values())
        print(f"\n=== {caminho}: {sum(map(len, por_tag.values()))} leituras, {len(por_tag)} tag(s), "
              f"{fim - inicio:.0f} s gravados ===")
        cab = "  tag (final)   leit.  leit/s  maior buraco  p99 buraco  " + "  ".join(f"T={t:g}s" for t in args.tempos)
        print(cab)
        total = defaultdict(int)
        for epc, ts in sorted(por_tag.items(), key=lambda kv: -len(kv[1])):
            ts.sort()
            # buracos entre leituras + do início da gravação até a 1ª leitura e da última até o fim
            buracos = [b - a for a, b in zip(ts, ts[1:])] + [ts[0] - inicio, fim - ts[-1]]
            dur = max(ts[-1] - ts[0], 1e-9)
            ordenados = sorted(buracos)
            p99 = ordenados[min(len(ordenados) - 1, int(0.99 * len(ordenados)))]
            falsas = []
            for t in args.tempos:
                n = sum(1 for b in buracos if b >= t)
                total[t] += n
                falsas.append(f"{n:>6d}")
            print(f"  …{epc[-10:]}  {len(ts):6d}  {len(ts) / dur:6.1f}  {max(buracos):10.1f} s  {p99:8.2f} s  "
                  + "  ".join(falsas))
        print("  remoções falsas (soma): " + "  ".join(f"T={t:g}s: {total[t]}" for t in args.tempos))
        print("  (só vale se os produtos ficaram PARADOS no cesto durante toda a gravação)")
        ok = [t for t in args.tempos if total[t] == 0]
        if ok:
            print(f"  menor T sem remoção falsa nesta gravação: {min(ok):g} s (use uma margem acima disso)")


if __name__ == "__main__":
    main()
