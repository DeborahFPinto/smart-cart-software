#!/usr/bin/env python3
"""Gera firmware/smartcart/produtos.h: o CATÁLOGO DE RESERVA, compilado junto com o firmware.

O carrinho usa o catálogo salvo na flash (/catalogo.json, LittleFS). Se não houver arquivo ou ele estiver estragado,
usa esta reserva. O produtos.h guarda o catálogo no MESMO formato da rota GET /catalogo da API (docs/API.md), como
texto, e o firmware lê com o mesmo leitor (catalogo.h): um caminho só, testado no PC.

Entrada (padrão: catalogo_reserva.json, na raiz do repositório), em um destes formatos:
  - o JSON da rota /catalogo: {"versao": N, "produtos": [{"id", "nome", "preco"}], "tags": [{"epc", "produto"}]};
  - o formato antigo do produtos.json: lista de tags [{"epc", "nome", "preco" (reais), "sku"}]; tags com o mesmo
    "sku" viram um produto só (ids 1, 2, 3... na ordem em que aparecem; versão 0).

Uso:
  python tools/gerar_produtos_h.py --baixar      # baixa o catálogo atual da API (token do segredos.h) e gera
  python tools/gerar_produtos_h.py [entrada.json] [saida.h]
"""
import argparse
import json
import os
import re
import sys
import urllib.request

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENTRADA = os.path.join(RAIZ, "catalogo_reserva.json")
SAIDA = os.path.join(RAIZ, "firmware", "smartcart", "produtos.h")
SEGREDOS = os.path.join(RAIZ, "firmware", "smartcart", "segredos.h")
EPC = re.compile(r"^[0-9A-F]{24}$")


def baixar():
    with open(SEGREDOS, encoding="utf-8") as f:
        s = f.read()
    url = re.search(r'#define\s+API_URL\s+"([^"]+)"', s).group(1)
    token = re.search(r'#define\s+CARRINHO_TOKEN\s+"([^"]+)"', s).group(1)
    req = urllib.request.Request(url.rstrip("/") + "/catalogo?versao=0", headers={"x-carrinho-token": token})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def do_formato_antigo(lista):
    produtos, por_chave, tags = [], {}, []
    for t in lista:
        epc = t["epc"].strip().upper()
        chave = ("sku", str(t["sku"]).strip()) if t.get("sku") else ("epc", epc)
        if chave not in por_chave:
            por_chave[chave] = len(produtos) + 1
            produtos.append({"id": por_chave[chave], "nome": "", "preco": None})
        p = produtos[por_chave[chave] - 1]
        if not p["nome"] and t.get("nome"):
            p["nome"] = t["nome"]
        if p["preco"] is None and t.get("preco") is not None:
            p["preco"] = int(round(float(t["preco"]) * 100))
        tags.append({"epc": epc, "produto": por_chave[chave]})
    sem_preco = [p["id"] for p in produtos if p["preco"] is None or not p["nome"]]
    if sem_preco:
        sys.exit(f"produtos sem nome ou preço no formato antigo (ids {sem_preco}): preencha antes de gerar")
    return {"versao": 0, "produtos": produtos, "tags": tags}


def validar(cat):
    ids = set()
    for p in cat["produtos"]:
        if not isinstance(p.get("id"), int) or p["id"] < 1 or p["id"] in ids:
            sys.exit(f"produto com id inválido ou repetido: {p}")
        if not isinstance(p.get("preco"), int) or p["preco"] < 0 or not p.get("nome"):
            sys.exit(f"produto sem nome ou com preço inválido: {p}")
        if p["preco"] < 500:
            print(f"aviso: {p['nome']} custa menos que R$ 5,00 (mínimo do PIX no Asaas)")
        ids.add(p["id"])
    epcs = set()
    for t in cat["tags"]:
        epc = str(t.get("epc", "")).upper()
        if not EPC.match(epc) or epc in epcs:
            sys.exit(f"tag com EPC inválido ou repetido: {t}")
        if t.get("produto") not in ids:
            sys.exit(f"tag aponta para um produto que não está no catálogo: {t}")
        epcs.add(epc)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("entrada", nargs="?", default=ENTRADA)
    ap.add_argument("saida", nargs="?", default=SAIDA)
    ap.add_argument("--baixar", action="store_true", help="baixa da API e grava em catalogo_reserva.json antes de gerar")
    args = ap.parse_args()

    if args.baixar:
        cat = baixar()
        with open(args.entrada, "w", encoding="utf-8", newline="\n") as f:
            json.dump(cat, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print(f"catálogo versão {cat['versao']} baixado da API -> {os.path.relpath(args.entrada, RAIZ)}")
    else:
        with open(args.entrada, encoding="utf-8") as f:
            cat = json.load(f)
    if isinstance(cat, list):
        cat = do_formato_antigo(cat)
    validar(cat)

    compacto = json.dumps(
        {"versao": cat["versao"],
         "produtos": [{"id": p["id"], "nome": p["nome"], "preco": p["preco"]} for p in sorted(cat["produtos"], key=lambda p: p["id"])],
         "tags": [{"epc": t["epc"].upper(), "produto": t["produto"]} for t in sorted(cat["tags"], key=lambda t: t["epc"].upper())]},
        ensure_ascii=False, separators=(",", ":"))
    if ")json\"" in compacto:
        sys.exit("o catálogo contém a sequência )json\" e quebraria o texto do produtos.h")
    linhas = [compacto[i:i + 110] for i in range(0, len(compacto), 110)]  # linhas curtas (o texto continua igual)
    with open(args.saida, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "// GERADO por tools/gerar_produtos_h.py - não edite à mão.\n"
            "// Catálogo de RESERVA: usado quando a flash não tem /catalogo.json válido. Mesmo formato da rota\n"
            "// GET /catalogo (docs/API.md); o firmware lê com catalogo.h. Para atualizar: python tools/gerar_produtos_h.py --baixar\n"
            "#pragma once\n\n"
            f"// versão {cat['versao']}: {len(cat['produtos'])} produto(s), {len(cat['tags'])} tag(s)\n"
            "static const char CATALOGO_RESERVA[] =\n"
            + "\n".join(f'    R"json({l})json"' for l in linhas) + ";\n")
    print(f"{len(cat['tags'])} tag(s), {len(cat['produtos'])} produto(s), versão {cat['versao']} -> {os.path.relpath(args.saida, RAIZ)}")


if __name__ == "__main__":
    main()
