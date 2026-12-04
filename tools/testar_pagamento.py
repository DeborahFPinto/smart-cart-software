#!/usr/bin/env python3
"""Testa o pagamento (fase 6) de ponta a ponta, com as funções publicadas e o Asaas de PRODUÇÃO.

Sem opções (não gasta nada): webhook com token errado -> 401; produto inativo -> 409; valor abaixo do mínimo do Asaas;
POST /cobranca -> venda + PIX; repetir a mesma sessão -> mesma venda e uma cobrança só no Asaas; GET -> aguardando;
DELETE -> cancelado no banco e cobrança removida no Asaas; DELETE de novo -> continua cancelado.

Com --pagar: cria uma cobrança de verdade (padrão R$ 5,00: 2 x Água 500ml), salva o QR em PNG e mostra o "copia e
cola". Pague com o app do banco; o script consulta GET /cobranca/{id} a cada 3 s até virar "pago", confere que o
estoque baixou UMA vez e reenvia o webhook (evento repetido) para conferir que o estoque não baixa de novo.

Lê SUPABASE_URL, SUPABASE_SECRET_KEY, ASAAS_API_KEY e ASAAS_WEBHOOK_TOKEN do .env (padrão ../.env) e o token do
carrinho de firmware/smartcart/segredos.h. Nada secreto é impresso.

Uso:  python tools/testar_pagamento.py            |   python tools/testar_pagamento.py --pagar [--qtd 2]
"""
import argparse
import base64
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
import uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from novo_carrinho import RAIZ, SEGREDOS  # noqa: E402
from configurar_asaas import BASE as ASAAS, ler_env  # noqa: E402

UA = {"User-Agent": "SmartCart/1.0 (testar_pagamento.py)"}


def pedir(metodo, url, corpo=None, headers=None):
    """(status, json ou None). Não lança exceção em 4xx/5xx."""
    h = dict(headers or {})
    dados = None
    if corpo is not None:
        h["Content-Type"] = "application/json"
        dados = corpo if isinstance(corpo, bytes) else json.dumps(corpo).encode()
    req = urllib.request.Request(url, method=metodo, data=dados, headers=h)
    try:
        with urllib.request.urlopen(req, timeout=40) as r:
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
    ap.add_argument("--pagar", action="store_true", help="faz um pagamento PIX de verdade")
    ap.add_argument("--produto", default="AGUA-500", help="SKU do produto usado nos testes")
    ap.add_argument("--qtd", type=int, default=1, help="quantidade no teste pago (1 x R$ 5,00)")
    ap.add_argument("--env", default=os.path.join(RAIZ, "..", ".env"))
    args = ap.parse_args()

    env = ler_env(args.env)
    url = env["SUPABASE_URL"].rstrip("/")
    api = f"{url}/functions/v1/carrinho"
    gancho = f"{url}/functions/v1/asaas-webhook"
    adm = {"apikey": env["SUPABASE_SECRET_KEY"]}
    asaas = {"access_token": env["ASAAS_API_KEY"], **UA}
    with open(SEGREDOS, encoding="utf-8") as f:
        tok = {"x-carrinho-token": re.search(r'#define\s+CARRINHO_TOKEN\s+"([^"]+)"', f.read()).group(1)}

    falhas = []

    def confere(nome, ok, detalhe=None):
        print(("ok     " if ok else "FALHOU ") + nome + ("" if ok else f"  -> {detalhe}"))
        if not ok:
            falhas.append(nome)

    def venda_do_banco(vid):
        _, v = pedir("GET", f"{url}/rest/v1/vendas?id=eq.{vid}&select=*", headers=adm)
        return v[0] if v else None

    def estoque(pid):
        _, p = pedir("GET", f"{url}/rest/v1/produtos?id=eq.{pid}&select=estoque", headers=adm)
        return p[0]["estoque"]

    _, prods = pedir("GET", f"{url}/rest/v1/produtos?sku=eq.{args.produto}&select=id,nome,preco,ativo", headers=adm)
    if not prods:
        sys.exit(f"produto {args.produto} não existe")
    prod = prods[0]
    print(f"produto de teste: {prod['nome']} (id {prod['id']}, R$ {prod['preco'] / 100:.2f})\n")

    # webhook com token errado
    s, b = pedir("POST", gancho, {"event": "PAYMENT_RECEIVED", "payment": {"id": "pay_x"}}, {"asaas-access-token": "errado"})
    confere("webhook com token errado -> 401", s == 401, (s, b))
    s, b = pedir("POST", gancho, {"event": "PAYMENT_RECEIVED", "payment": {"id": "pay_de_outro_sistema"}},
                 {"asaas-access-token": env["ASAAS_WEBHOOK_TOKEN"]})
    confere("webhook de cobrança que não é nossa -> 200 ignorado", s == 200 and b.get("ignorado") is True, (s, b))

    # produto inativo
    pedir("PATCH", f"{url}/rest/v1/produtos?id=eq.{prod['id']}", {"ativo": False}, adm)
    try:
        s, b = pedir("POST", f"{api}/cobranca", {"sessao": str(uuid.uuid4()), "itens": [{"produto": prod["id"], "qtd": 1}]}, tok)
        confere("produto inativo -> 409", s == 409 and "indisponivel" in b.get("erro", ""), (s, b))
    finally:
        pedir("PATCH", f"{url}/rest/v1/produtos?id=eq.{prod['id']}", {"ativo": True}, adm)

    s, b = pedir("POST", f"{api}/cobranca", {"sessao": "nao-e-uuid", "itens": [{"produto": prod["id"], "qtd": 1}]}, tok)
    confere("sessão inválida -> 400", s == 400, (s, b))

    if not args.pagar:
        # o Asaas recusa PIX abaixo de R$ 5,00: a função responde 409 antes de criar a venda
        # (desde a migration preco_minimo o banco não aceita produto abaixo disso; fica para um produto antigo)
        if prod["preco"] < 500:
            sessao_min = str(uuid.uuid4())
            s, b = pedir("POST", f"{api}/cobranca", {"sessao": sessao_min, "itens": [{"produto": prod["id"], "qtd": 1}]}, tok)
            confere("abaixo de R$ 5,00 -> 409 valor minimo", s == 409 and b.get("minimo") == 500, (s, b))
            _, v = pedir("GET", f"{url}/rest/v1/vendas?sessao=eq.{sessao_min}&select=id", headers=adm)
            confere("  e nenhuma venda criada", v == [], v)

        sessao = str(uuid.uuid4())
        pedido = {"sessao": sessao, "itens": [{"produto": prod["id"], "qtd": args.qtd}]}
        s, c1 = pedir("POST", f"{api}/cobranca", pedido, tok)
        ok = s == 200 and c1.get("pix_payload", "").startswith("000201") and c1["valor"] == args.qtd * prod["preco"]
        confere(f"POST /cobranca -> venda, valor {args.qtd * prod['preco']} e pix_payload", ok, (s, c1))
        if not ok:
            sys.exit(1)
        print(f"       venda {c1['venda_id']}  expira_em {c1['expira_em']}")
        s, c2 = pedir("POST", f"{api}/cobranca", pedido, tok)
        confere("mesma sessão -> mesma venda", s == 200 and c2["venda_id"] == c1["venda_id"] and c2["pix_payload"] == c1["pix_payload"], (s, c2))
        _, lista = pedir("GET", f"{ASAAS}/payments?externalReference={c1['venda_id']}", headers=asaas)
        confere("uma cobrança só no Asaas", lista.get("totalCount") == 1, lista.get("totalCount"))
        s, b = pedir("GET", f"{api}/cobranca/{c1['venda_id']}", headers=tok)
        confere("GET /cobranca/{id} -> aguardando", s == 200 and b == {"status": "aguardando"}, (s, b))
        s, b = pedir("GET", f"{api}/cobranca/{uuid.uuid4()}", headers=tok)
        confere("GET de venda que não existe -> 404", s == 404, (s, b))
        s, b = pedir("DELETE", f"{api}/cobranca/{c1['venda_id']}", headers=tok)
        confere("DELETE -> cancelado", s == 200 and b == {"status": "cancelado"}, (s, b))
        pid = venda_do_banco(c1["venda_id"])["asaas_payment_id"]
        _, p = pedir("GET", f"{ASAAS}/payments/{pid}", headers=asaas)
        confere("cobrança removida no Asaas", p.get("deleted") is True, p.get("deleted"))
        s, b = pedir("DELETE", f"{api}/cobranca/{c1['venda_id']}", headers=tok)
        confere("DELETE de novo -> continua cancelado", s == 200 and b == {"status": "cancelado"}, (s, b))
        pedir("DELETE", f"{url}/rest/v1/vendas?id=eq.{c1['venda_id']}", headers=adm)  # não deixa a venda de teste no banco
    else:
        est0 = estoque(prod["id"])
        s, c = pedir("POST", f"{api}/cobranca", {"sessao": str(uuid.uuid4()), "itens": [{"produto": prod["id"], "qtd": args.qtd}]}, tok)
        if s != 200:
            sys.exit(f"não criou a cobrança: {s} {c}")
        venda = venda_do_banco(c["venda_id"])
        _, qr = pedir("GET", f"{ASAAS}/payments/{venda['asaas_payment_id']}/pixQrCode", headers=asaas)
        png = os.path.join(RAIZ, "build", "pix_teste.png")
        os.makedirs(os.path.dirname(png), exist_ok=True)
        with open(png, "wb") as f:
            f.write(base64.b64decode(qr["encodedImage"]))
        print(f"\nCOBRANÇA DE R$ {c['valor'] / 100:.2f}  (venda {c['venda_id']}, expira {c['expira_em']})")
        print(f"QR salvo em {png}  (build/ fica fora do git)")
        print(f"PIX copia e cola:\n{c['pix_payload']}\n")
        if os.name == "nt":
            try:
                os.startfile(png)  # abre o QR na tela
            except OSError:
                print("(não consegui abrir o PNG sozinho: abra o arquivo acima ou use o copia e cola)")
        print("Aguardando o pagamento (GET /cobranca a cada 3 s; Ctrl+C para desistir e cancelar)...")
        t0 = time.time()
        try:
            while True:
                s, b = pedir("GET", f"{api}/cobranca/{c['venda_id']}", headers=tok)
                if s == 200 and b["status"] != "aguardando":
                    break
                if time.time() - t0 > 16 * 60:
                    break
                time.sleep(3)
        except KeyboardInterrupt:
            s, b = pedir("DELETE", f"{api}/cobranca/{c['venda_id']}", headers=tok)
            sys.exit(f"\ncancelado: {s} {b}")
        dt = time.time() - t0
        confere(f"virou pago ({dt:.0f} s depois de criar)", b.get("status") == "pago", b)
        if b.get("status") == "pago":
            est1 = estoque(prod["id"])
            confere(f"estoque baixou {args.qtd} uma vez ({est0} -> {est1})", est1 == est0 - args.qtd, (est0, est1))
            evento = {"id": "evt_repetido", "event": "PAYMENT_RECEIVED",
                      "payment": {"id": venda["asaas_payment_id"], "externalReference": c["venda_id"], "status": "RECEIVED"}}
            s, r = pedir("POST", gancho, evento, {"asaas-access-token": env["ASAAS_WEBHOOK_TOKEN"]})
            confere("webhook repetido -> 200", s == 200, (s, r))
            confere("estoque não baixou de novo", estoque(prod["id"]) == est1, estoque(prod["id"]))
            pago = venda_do_banco(c["venda_id"])
            confere("pago_em preenchido", pago.get("pago_em") is not None, pago.get("pago_em"))
            s, r = pedir("DELETE", f"{api}/cobranca/{c['venda_id']}", headers=tok)
            confere("DELETE de venda paga -> 409 com status pago", s == 409 and r.get("status") == "pago", (s, r))

    print(f"\n{'tudo certo' if not falhas else f'{len(falhas)} falha(s)'}")
    sys.exit(1 if falhas else 0)


if __name__ == "__main__":
    main()
