#!/usr/bin/env python3
"""Testa a Edge Function "carrinho" publicada no Supabase, de ponta a ponta (como o carrinho faria).

Confere: 401 sem token / token errado, 404, 405, 400; GET /catalogo (200 com produtos e tags, 304 na versão atual);
mudar um preço sobe a versão e o catálogo seguinte traz o preço novo; POST /status anota EPC desconhecido e atualiza
ultimo_contato. No fim desfaz o que mudou (preço, EPC de teste, fw do carrinho).

Lê o token do carrinho de firmware/smartcart/segredos.h (gerado por tools/novo_carrinho.py) e SUPABASE_URL /
SUPABASE_SECRET_KEY do .env (padrão: ../.env, fora do repositório). Nada secreto é impresso.

Uso:  python tools/testar_api_carrinho.py [--env ../.env]
"""
import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from novo_carrinho import RAIZ, SEGREDOS, ler_env  # noqa: E402

EPC_TESTE = "FFFFFFFFFFFFFFFFFFFF0001"


def pedir(metodo, url, corpo=None, headers=None):
    """(status, json ou None). Não lança exceção em 4xx/5xx."""
    dados = None if corpo is None else (corpo if isinstance(corpo, bytes) else json.dumps(corpo).encode())
    req = urllib.request.Request(url, method=metodo, data=dados, headers=headers or {})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            b = r.read()
            return r.status, (json.loads(b) if b else None)
    except urllib.error.HTTPError as e:
        b = e.read()
        try:
            return e.code, (json.loads(b) if b else None)
        except ValueError:
            return e.code, b[:200]


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--env", default=os.path.join(RAIZ, "..", ".env"))
    args = ap.parse_args()

    env = ler_env(args.env)
    url, chave = env.get("SUPABASE_URL", "").rstrip("/"), env.get("SUPABASE_SECRET_KEY", "")
    if not url or not chave:
        sys.exit(f"faltam SUPABASE_URL e/ou SUPABASE_SECRET_KEY (ambiente ou {args.env})")
    if not os.path.exists(SEGREDOS):
        sys.exit("falta firmware/smartcart/segredos.h: rode antes  python tools/novo_carrinho.py carrinho-01")
    with open(SEGREDOS, encoding="utf-8") as f:
        segredos = f.read()
    m_tok = re.search(r'#define\s+CARRINHO_TOKEN\s+"([^"]+)"', segredos)
    m_id = re.search(r'#define\s+CARRINHO_ID\s+"([^"]+)"', segredos)
    if not m_tok or not m_id:
        sys.exit("segredos.h sem CARRINHO_TOKEN/CARRINHO_ID")
    api = f"{url}/functions/v1/carrinho"
    tok = {"x-carrinho-token": m_tok.group(1)}
    adm = {"apikey": chave, "Content-Type": "application/json"}  # chave secreta: só para preparar e conferir

    falhas = []

    def confere(nome, ok, detalhe=None):
        print(("ok     " if ok else "FALHOU ") + nome + ("" if ok else f"  -> {detalhe}"))
        if not ok:
            falhas.append(nome)

    s, b = pedir("GET", f"{api}/catalogo?versao=0")
    confere("sem token -> 401", s == 401 and b == {"erro": "token ausente"}, (s, b))
    s, b = pedir("GET", f"{api}/catalogo?versao=0", headers={"x-carrinho-token": "errado"})
    confere("token errado -> 401", s == 401 and b == {"erro": "token invalido"}, (s, b))
    s, b = pedir("GET", f"{api}/nada", headers=tok)
    confere("rota inexistente -> 404", s == 404, (s, b))
    s, b = pedir("POST", f"{api}/catalogo", {}, headers=tok)
    confere("método errado -> 405", s == 405, (s, b))
    s, b = pedir("GET", f"{api}/catalogo?versao=x", headers=tok)
    confere("versão inválida -> 400", s == 400, (s, b))

    s, cat = pedir("GET", f"{api}/catalogo?versao=0", headers=tok)
    ok = s == 200 and isinstance(cat, dict) and cat.get("produtos") and cat.get("tags") is not None
    confere("GET /catalogo?versao=0 -> 200 com produtos e tags", ok, (s, cat))
    if not ok:
        sys.exit(1)
    print(f"       versão {cat['versao']}: {len(cat['produtos'])} produtos ativos, {len(cat['tags'])} tags")
    s, b = pedir("GET", f"{api}/catalogo?versao={cat['versao']}", headers=tok)
    confere("na versão atual -> 304", s == 304, (s, b))

    p = cat["produtos"][-1]
    pedir("PATCH", f"{url}/rest/v1/produtos?id=eq.{p['id']}", {"preco": p["preco"] + 1}, adm)
    try:
        s, cat2 = pedir("GET", f"{api}/catalogo?versao={cat['versao']}", headers=tok)
        novo = next((x["preco"] for x in cat2["produtos"] if x["id"] == p["id"]), None) if s == 200 else None
        confere("preço alterado -> versão sobe e traz o preço novo",
                s == 200 and cat2["versao"] > cat["versao"] and novo == p["preco"] + 1, (s, novo))
    finally:
        pedir("PATCH", f"{url}/rest/v1/produtos?id=eq.{p['id']}", {"preco": p["preco"]}, adm)

    cid = m_id.group(1)
    _, antes = pedir("GET", f"{url}/rest/v1/carrinhos?id=eq.{cid}&select=fw,bateria,ultimo_contato", headers=adm)
    antes = antes[0] if antes else {}
    try:
        corpo = {"bateria": None, "fw": "teste-api", "tags_desconhecidas": [EPC_TESTE.lower(), cat["tags"][0]["epc"], "lixo"]}
        s, b = pedir("POST", f"{api}/status", corpo, headers=tok)
        confere("POST /status -> 200 {ok: true}", s == 200 and b == {"ok": True}, (s, b))
        s, td = pedir("GET", f"{url}/rest/v1/tags_desconhecidas?epc=eq.{EPC_TESTE}&select=carrinho_id", headers=adm)
        confere("EPC desconhecido aparece em tags_desconhecidas", s == 200 and td == [{"carrinho_id": cid}], (s, td))
        s, td = pedir("GET", f"{url}/rest/v1/tags_desconhecidas?epc=eq.{cat['tags'][0]['epc']}&select=epc", headers=adm)
        confere("EPC cadastrado não vai para tags_desconhecidas", s == 200 and td == [], (s, td))
        s, c = pedir("GET", f"{url}/rest/v1/carrinhos?id=eq.{cid}&select=fw,ultimo_contato", headers=adm)
        confere("ultimo_contato e fw atualizados",
                s == 200 and c and c[0]["fw"] == "teste-api" and c[0]["ultimo_contato"] != antes.get("ultimo_contato"), (s, c))
        s, b = pedir("POST", f"{api}/status", b"{bateria", headers=tok)
        confere("JSON mal formado -> 400", s == 400 and isinstance(b, dict) and "erro" in b, (s, b))
        s, b = pedir("POST", f"{api}/status", {"bateria": 150}, headers=tok)
        confere("bateria 150 -> 400", s == 400, (s, b))
    finally:
        pedir("DELETE", f"{url}/rest/v1/tags_desconhecidas?epc=eq.{EPC_TESTE}", headers=adm)
        pedir("PATCH", f"{url}/rest/v1/carrinhos?id=eq.{cid}", {"fw": antes.get("fw"), "bateria": antes.get("bateria")}, adm)

    print(f"\n{'tudo certo' if not falhas else f'{len(falhas)} falha(s)'}")
    sys.exit(1 if falhas else 0)


if __name__ == "__main__":
    main()
