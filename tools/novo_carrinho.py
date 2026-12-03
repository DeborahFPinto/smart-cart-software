#!/usr/bin/env python3
"""Cadastra (ou troca o token de) um carrinho no Supabase e grava o token no segredos.h do firmware.

O token é gerado aqui, aleatório. No banco vai só o HASH SHA-256 dele (tabela carrinhos); o token em si fica
apenas no firmware/smartcart/segredos.h, que está no .gitignore. O token não é impresso na tela.

Precisa de SUPABASE_URL e SUPABASE_SECRET_KEY: lidos do ambiente ou de um arquivo .env (padrão: ../.env,
ou seja, a pasta Oficina_2, fora do repositório).

Uso:  python tools/novo_carrinho.py carrinho-01 [--env ../.env]
Rodar de novo para o mesmo id troca o token (o carrinho antigo para de ser aceito até regravar o firmware).
"""
import argparse
import hashlib
import json
import os
import re
import secrets
import sys
import urllib.error
import urllib.request

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEGREDOS = os.path.join(RAIZ, "firmware", "smartcart", "segredos.h")
EXEMPLO = os.path.join(RAIZ, "firmware", "smartcart", "segredos.exemplo.h")


def ler_env(caminho):
    valores = {}
    if caminho and os.path.exists(caminho):
        with open(caminho, encoding="utf-8") as f:
            for linha in f:
                linha = linha.strip()
                if linha and not linha.startswith("#") and "=" in linha:
                    chave, valor = linha.split("=", 1)
                    valores[chave.strip()] = valor.strip().strip('"').strip("'")
    for chave in ("SUPABASE_URL", "SUPABASE_SECRET_KEY"):
        if os.environ.get(chave):
            valores[chave] = os.environ[chave]
    return valores


def trocar_define(texto, nome, valor):
    linha = f'#define {nome} "{valor}"'
    padrao = re.compile(rf"^#define\s+{nome}\s+.*$", re.MULTILINE)
    if padrao.search(texto):
        return padrao.sub(lambda _: linha, texto)
    return texto.rstrip("\n") + "\n" + linha + "\n"


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")   # acentos no terminal do Windows
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("id", help="id do carrinho, ex.: carrinho-01 (minúsculas, números e hífen)")
    ap.add_argument("--env", default=os.path.join(RAIZ, "..", ".env"), help="arquivo .env com SUPABASE_URL e SUPABASE_SECRET_KEY")
    args = ap.parse_args()

    if not re.fullmatch(r"[a-z0-9-]{1,32}", args.id):
        sys.exit("id inválido: use até 32 caracteres entre a-z, 0-9 e hífen")
    env = ler_env(args.env)
    url, chave = env.get("SUPABASE_URL", "").rstrip("/"), env.get("SUPABASE_SECRET_KEY", "")
    if not url or not chave:
        sys.exit(f"faltam SUPABASE_URL e/ou SUPABASE_SECRET_KEY (ambiente ou {args.env})")

    token = secrets.token_hex(32)
    corpo = json.dumps({"id": args.id, "token_hash": hashlib.sha256(token.encode()).hexdigest()}).encode()
    pedido = urllib.request.Request(
        f"{url}/rest/v1/carrinhos?on_conflict=id", data=corpo, method="POST",
        headers={"apikey": chave, "Content-Type": "application/json",
                 "Prefer": "resolution=merge-duplicates,return=minimal"})
    try:
        with urllib.request.urlopen(pedido, timeout=20) as r:
            status = r.status
    except urllib.error.HTTPError as e:
        sys.exit(f"o Supabase recusou o cadastro: HTTP {e.code} {e.read().decode(errors='replace')[:300]}")
    print(f"carrinho '{args.id}' cadastrado no banco (HTTP {status}); token novo gerado.")

    origem = SEGREDOS if os.path.exists(SEGREDOS) else EXEMPLO
    with open(origem, encoding="utf-8") as f:
        texto = f.read()
    if origem == EXEMPLO:
        texto = texto.replace("Modelo dos segredos do carrinho. COPIE este arquivo para \"segredos.h\" (na mesma pasta) e preencha.",
                              "Segredos deste carrinho (gerado por tools/novo_carrinho.py). NÃO vai para o git.")
        texto = texto.replace("O segredos.h está no .gitignore: ele NUNCA vai para o git. Aqui só valores fictícios.",
                              "Preencha WIFI_SSID e WIFI_SENHA à mão.")
    texto = trocar_define(texto, "API_URL", f"{url}/functions/v1/carrinho")
    texto = trocar_define(texto, "CARRINHO_ID", args.id)
    texto = trocar_define(texto, "CARRINHO_TOKEN", token)
    with open(SEGREDOS, "w", encoding="utf-8", newline="\n") as f:
        f.write(texto)
    print(f"token gravado em {os.path.relpath(SEGREDOS, RAIZ)} (fora do git). Grave o firmware de novo para valer.")


if __name__ == "__main__":
    main()
