#!/usr/bin/env python3
"""Gera firmware/smartcart/produtos.h (tabela de produtos + tabela EPC -> produto) a partir de produtos.json.

Cada entrada de produtos.json é UMA tag: {"epc": "...", "nome": "...", "preco": 4.5, "sku": "LEITE-1L"}.
Entradas com o mesmo "sku" são o MESMO produto (o carrinho junta as tags dele numa linha com quantidade).
Sem "sku", cada tag é um produto próprio. Nome e preço do produto vêm da 1ª entrada do sku que os tiver.

Provisório para os testes: no firmware final a base fica na flash (LittleFS) e é sincronizada por Wi-Fi.
As fontes da tela não têm acentos: os nomes já saem convertidos para ASCII.

Uso:  python3 tools/gerar_produtos_h.py [produtos.json] [firmware/smartcart/produtos.h]
"""
import json
import sys
import unicodedata

entrada = sys.argv[1] if len(sys.argv) > 1 else "produtos.json"
saida = sys.argv[2] if len(sys.argv) > 2 else "firmware/smartcart/produtos.h"


def ascii_c(s):
    s = unicodedata.normalize("NFKD", s or "").encode("ascii", "ignore").decode()
    return s.replace("\\", "\\\\").replace('"', '\\"')[:30]


with open(entrada, encoding="utf-8") as f:
    entradas = json.load(f)

produtos = []  # [{"nome", "centavos"}]
por_chave = {}
tags = []  # (epc, índice do produto)
for p in entradas:
    epc = p["epc"].strip().upper()
    chave = ("sku", str(p["sku"]).strip()) if p.get("sku") else ("epc", epc)
    if chave not in por_chave:
        por_chave[chave] = len(produtos)
        produtos.append({"nome": "", "centavos": -1})
    prod = produtos[por_chave[chave]]
    if not prod["nome"] and p.get("nome"):
        prod["nome"] = ascii_c(p["nome"])
    if prod["centavos"] < 0 and p.get("preco") is not None:
        prod["centavos"] = int(round(float(p["preco"]) * 100))
    if any(e == epc for e, _ in tags):
        sys.exit(f"EPC repetido em {entrada}: {epc}")
    tags.append((epc, por_chave[chave]))

lp = [f'    {{"{p["nome"]}", {p["centavos"]}}},  // {i}' for i, p in enumerate(produtos)]
lt = [f'    {{"{e}", {i}}},' for e, i in tags]
with open(saida, "w", encoding="utf-8") as f:
    f.write(
        "// GERADO por tools/gerar_produtos_h.py a partir de produtos.json - não edite à mão.\n"
        "// centavos = -1 -> preço não cadastrado.  nome vazio -> ainda sem nome.\n"
        "// Várias tags podem apontar para o mesmo produto (mesmo \"sku\" no JSON).\n"
        "#pragma once\n#include <stdint.h>\n\n"
        "struct Produto {\n  const char* nome;\n  int32_t centavos;\n};\n"
        "struct TagProduto {\n  const char* epc;\n  int16_t produto;  // índice em PRODUTOS\n};\n\n"
        "static const Produto PRODUTOS[] = {\n" + "\n".join(lp) + "\n};\n"
        f"static const int N_PRODUTOS = {len(produtos)};\n\n"
        "static const TagProduto TAGS_PRODUTOS[] = {\n" + "\n".join(lt) + "\n};\n"
        f"static const int N_TAGS_PRODUTOS = {len(tags)};\n"
    )
print(f"{len(tags)} tag(s), {len(produtos)} produto(s) -> {saida}")
