#!/usr/bin/env python3
"""Mostra os eventos do carrinho que o ESP32 manda pela USB e grava todas as leituras (para calibrar).

Eventos (linhas do sketch):  #ADD,<EPC>,<RSSI>,<qtd>   #AUTO,<EPC>,<ms sem leitura>,<qtd>   #QTD,<EPC>,<qtd>
                             #DEL,<EPC>   #READY,<baud>,<dBm>   #CFG,<auto 0/1>,<ms>
                             #T,<x>,<y> (toque)   #PAGO,<itens>,<centavos>
Depuração (log.h):          #LOG,<MODULO>,<texto>   (ex.: #LOG,REDE,conectado)
Leituras (#R,<EPC>,<RSSI>) vão para o CSV, com o instante, para comparar depois com os eventos.

Uso:  python3 tools/monitor_carrinho.py --segundos 300 --csv medicoes/teste_carrinho.csv
      python3 tools/monitor_carrinho.py --porta COM16 --log REDE      # só o log da rede
      python3 tools/monitor_carrinho.py --porta COM16 --log NENHUM    # sem linhas #LOG
"""
import argparse
import csv
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capturar_tags import Porta  # noqa: E402

LINHA = re.compile(rb"#(?:(ADD|AUTO|QTD|DEL|READY|CFG|PAGO|T|R),([0-9A-Z,\-]*)|LOG,([A-Z_]+),([\x20-\x7d]*))\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", default="/dev/ttyUSB0")
    ap.add_argument("--segundos", type=float, default=300)
    ap.add_argument("--csv", default="leituras_carrinho.csv")
    ap.add_argument("--log", default="TODOS", help="módulo do #LOG a mostrar (RFID, REDE...), TODOS ou NENHUM")
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # console do Windows

    porta = Porta(args.porta)
    t0 = time.time()
    buf = b""
    leituras = []
    eventos = []
    print(f"Monitorando por {args.segundos:.0f} s...")
    try:
        while time.time() - t0 < args.segundos:
            buf += porta.read()
            ultimo = 0
            for m in LINHA.finditer(buf):
                ultimo = m.end()
                t = time.time() - t0
                if m.group(3):  # #LOG,<MODULO>,<texto>
                    modulo = m.group(3).decode()
                    if args.log.upper() in ("TODOS", modulo):
                        print(f"t={t:6.1f}s  [log {modulo}] {m.group(4).decode(errors='replace')}", flush=True)
                    continue
                tipo, campos = m.group(1).decode(), m.group(2).decode().split(",")
                if tipo == "R":
                    leituras.append((t, campos[0], int(campos[1])))
                    continue
                fim = lambda e: "..." + e[-6:]  # noqa: E731
                if tipo == "ADD":
                    txt = f"[+] ADICIONADO {fim(campos[0])}  qtd {campos[2]}  (RSSI {campos[1]} dBm)"
                elif tipo == "AUTO":
                    txt = f"[auto] SAIU    {fim(campos[0])}  qtd {campos[2]}  ({int(campos[1]) / 1000:.1f} s sem leitura)"
                elif tipo == "QTD":
                    txt = f"    qtd manual {fim(campos[0])} -> {campos[1]}"
                elif tipo == "DEL":
                    txt = f"[-] REMOVIDO   {fim(campos[0])}  (tela)"
                elif tipo == "READY":
                    txt = f"módulo pronto ({campos[1]} dBm)"
                elif tipo == "CFG":
                    txt = f"remoção automática: {'%.0f s' % (int(campos[1]) / 1000) if campos[0] == '1' else 'desligada'}"
                elif tipo == "T":
                    txt = f"    toque x={campos[0]} y={campos[1]}"
                else:  # PAGO
                    c = int(campos[1])
                    txt = f"[$] PAGO (simulado): {campos[0]} item(ns), R$ {c // 100},{c % 100:02d}"
                eventos.append((t, txt))
                print(f"t={t:6.1f}s  {txt}", flush=True)
            buf = buf[ultimo:] if ultimo else buf[-200:]
    except KeyboardInterrupt:
        pass
    finally:
        porta.close()
    with open(args.csv, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["t_s", "epc", "rssi_dbm"])
        w.writerows((f"{t:.3f}", e, r) for t, e, r in leituras)
    print(f"\n{len(eventos)} evento(s), {len(leituras)} leituras gravadas em {args.csv}")


if __name__ == "__main__":
    main()
