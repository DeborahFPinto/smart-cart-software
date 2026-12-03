#!/usr/bin/env python3
"""Lê as tags que o ESP32 informa pela USB e monta a base de produtos (produtos.json).

O sketch firmware/smartcart manda linhas de texto para o PC:
    #READY,<baud>,<dBm>                  módulo configurado
    #TAG+,<EPC>,<RSSI>                   tag entrou no campo
    #TAG-,<EPC>,<leituras>,<RSSI máx>    tag saiu
No modo UART0 (GPIO1/3) essas linhas vêm misturadas com os comandos binários que o ESP manda ao
módulo; o script simplesmente procura o padrão "#TAG..." no fluxo de bytes.

Uso:
    python3 tools/capturar_tags.py                      # só registra EPCs novos (nome/preço vazios)
    python3 tools/capturar_tags.py --interativo         # pergunta nome e preço de cada tag nova
    python3 tools/capturar_tags.py --porta /dev/ttyUSB0 --base produtos.json

Abrir a porta NÃO reinicia o ESP32 (DTR e RTS ficam ambos ativos). No Linux, o usuário precisa estar no
grupo dialout. Usa o pyserial se estiver instalado (necessário no Windows); senão usa termios (Linux/macOS).
"""
import argparse
import json
import os
import re
import sys
import time

LINE_RE = re.compile(rb"#(TAG\+|TAG-|READY),([0-9A-F,\-]*)\n")


# ------------------------------------------------------------------ porta serial
class Porta:
    def __init__(self, nome, baud=115200):
        try:
            import serial  # pyserial

            self._s = serial.Serial(nome, baud, timeout=0.1)
            self.read = lambda: self._s.read(4096)
            self.close = self._s.close
        except ImportError:
            import termios

            self._fd = os.open(nome, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            a = termios.tcgetattr(self._fd)
            a[0] = a[1] = a[3] = 0
            a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
            a[4] = a[5] = getattr(termios, f"B{baud}")
            termios.tcsetattr(self._fd, termios.TCSANOW, a)
            self.close = lambda: os.close(self._fd)

    def read(self):  # substituído pelo pyserial quando disponível
        try:
            return os.read(self._fd, 4096)
        except BlockingIOError:
            time.sleep(0.02)
            return b""


# ------------------------------------------------------------------ base de produtos
def carregar(caminho):
    if not os.path.exists(caminho):
        return []
    with open(caminho, encoding="utf-8") as f:
        return json.load(f)


def salvar(caminho, produtos):
    tmp = caminho + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(produtos, f, ensure_ascii=False, indent=2)
        f.write("\n")
    os.replace(tmp, caminho)


def perguntar_produto(epc):
    print(f"\n  Tag NOVA {epc}")
    nome = input("    nome do produto (Enter = deixar em branco): ").strip()
    while True:
        p = input("    preço em R$ (ex.: 12,90; Enter = em branco): ").strip().replace(",", ".")
        if not p:
            return nome, None
        try:
            return nome, round(float(p), 2)
        except ValueError:
            print("    valor inválido")


# ------------------------------------------------------------------ principal
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", default="/dev/ttyUSB0")
    ap.add_argument("--base", default="produtos.json")
    ap.add_argument("--interativo", action="store_true", help="pergunta nome e preço de cada tag nova")
    args = ap.parse_args()

    produtos = carregar(args.base)
    por_epc = {p["epc"]: p for p in produtos}
    print(f"Base: {args.base} ({len(produtos)} produto(s)). Porta: {args.porta}. Ctrl+C para sair.")

    porta = Porta(args.porta)
    buf = b""
    try:
        while True:
            buf += porta.read()
            ultimo = 0
            for m in LINE_RE.finditer(buf):
                ultimo = m.end()
                tipo, campos = m.group(1).decode(), m.group(2).decode().split(",")
                hora = time.strftime("%H:%M:%S")
                if tipo == "READY":
                    print(f"[{hora}] módulo pronto ({campos[0]} baud, {campos[1]} dBm)")
                elif tipo == "TAG-":
                    epc = campos[0]
                    nome = por_epc.get(epc, {}).get("nome") or "?"
                    print(f"[{hora}] [-] {epc}  {nome}  ({campos[1]} leituras, RSSI máx {campos[2]} dBm)")
                else:  # TAG+
                    epc, rssi = campos[0], int(campos[1])
                    p = por_epc.get(epc)
                    if p:
                        preco = f"R$ {p['preco']:.2f}".replace(".", ",") if p.get("preco") is not None else "sem preço"
                        print(f"[{hora}] [+] {epc}  {p.get('nome') or '?'}  {preco}  RSSI {rssi} dBm")
                        continue
                    nome, preco = perguntar_produto(epc) if args.interativo else ("", None)
                    p = {"epc": epc, "nome": nome, "preco": preco}
                    produtos.append(p)
                    por_epc[epc] = p
                    salvar(args.base, produtos)
                    print(f"[{hora}] [+] {epc}  NOVA -> salva na base ({len(produtos)} produto(s))  RSSI {rssi} dBm")
            # descarta o que já foi processado; guarda só um pedaço do fim (pode ser uma linha pela metade)
            buf = buf[ultimo:] if ultimo else buf[-200:]
    except KeyboardInterrupt:
        print(f"\nFim. {len(produtos)} produto(s) em {args.base}.")
    finally:
        porta.close()


if __name__ == "__main__":
    main()
