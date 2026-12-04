#!/usr/bin/env python3
"""Prepara o Asaas e o Supabase para o pagamento (fase 6). Pode rodar de novo: não duplica nada.

1. Confere a conta do Asaas (aprovada) e se há chave PIX ativa.
2. Acha ou cria o cliente fixo "Consumidor SmartCart" (notificações DESLIGADAS: o Asaas não manda e-mail/SMS).
3. Gera o token do webhook (ASAAS_WEBHOOK_TOKEN) se o .env ainda não tiver e o acrescenta ao .env.
4. Grava os secrets das Edge Functions no Supabase: ASAAS_API_KEY, ASAAS_BASE_URL, ASAAS_CLIENTE_ID, ASAAS_WEBHOOK_TOKEN.
   Confere depois pelo resumo (SHA-256) que o Supabase mostra; nenhum valor secreto é impresso.
5. Acha ou cria o webhook "SmartCart" no Asaas apontando para a função asaas-webhook.
   A conta pode ter outros webhooks (de outros sistemas): eles não são tocados.

Lê do .env (padrão ../.env, fora do repositório): ASAAS_API_KEY, SUPABASE_URL e, se existir, ASAAS_WEBHOOK_TOKEN.
O CPF/CNPJ do cliente fixo só é pedido se o cliente ainda não existir (não fica gravado em lugar nenhum além do Asaas).

Uso:  python tools/configurar_asaas.py [--cpf 00000000000] [--email quem@recebe.avisos] [--env ../.env]
Trocar a chave do Asaas: atualize ASAAS_API_KEY no .env e rode de novo.
"""
import argparse
import hashlib
import json
import os
import secrets
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = "https://api.asaas.com/v3"
NOME_CLIENTE = "Consumidor SmartCart"
NOME_WEBHOOK = "SmartCart"
EVENTOS = ["PAYMENT_RECEIVED", "PAYMENT_CONFIRMED", "PAYMENT_OVERDUE", "PAYMENT_DELETED"]
PROJETO = "inyfohkrnmkoxtohldil"


def ler_env(caminho):
    valores = {}
    with open(caminho, encoding="utf-8") as f:
        for linha in f:
            linha = linha.strip()
            if linha and not linha.startswith("#") and "=" in linha:
                k, v = linha.split("=", 1)
                valores[k.strip()] = v.strip().strip('"').strip("'")
    return valores


class Asaas:
    def __init__(self, chave):
        self.h = {"access_token": chave, "User-Agent": "SmartCart/1.0 (configurar_asaas.py)"}

    def pedir(self, metodo, caminho, corpo=None):
        h = dict(self.h)
        dados = None
        if corpo is not None:
            h["Content-Type"] = "application/json"
            dados = json.dumps(corpo).encode()
        req = urllib.request.Request(BASE + caminho, data=dados, method=metodo, headers=h)
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                return json.load(r)
        except urllib.error.HTTPError as e:
            sys.exit(f"Asaas recusou {metodo} {caminho}: HTTP {e.code} {e.read().decode(errors='replace')[:400]}")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cpf", help="CPF/CNPJ do cliente fixo (só na primeira vez)")
    ap.add_argument("--email", help="e-mail que o Asaas avisa se o webhook falhar (padrão: o da conta)")
    ap.add_argument("--env", default=os.path.join(RAIZ, "..", ".env"))
    args = ap.parse_args()

    env = ler_env(args.env)
    for k in ("ASAAS_API_KEY", "SUPABASE_URL"):
        if not env.get(k):
            sys.exit(f"falta {k} em {args.env}")
    asaas = Asaas(env["ASAAS_API_KEY"])

    # 1. conta e chave PIX
    st = asaas.pedir("GET", "/myAccount/status")
    if st.get("general") != "APPROVED":
        sys.exit(f"conta do Asaas ainda não aprovada: {st}")
    chaves = asaas.pedir("GET", "/pix/addressKeys?status=ACTIVE")
    if not chaves.get("totalCount"):
        sys.exit("a conta não tem chave PIX ativa: cadastre uma no painel do Asaas antes")
    print(f"conta aprovada; {chaves['totalCount']} chave(s) PIX ativa(s)")

    # 2. cliente fixo
    achados = asaas.pedir("GET", "/customers?" + urllib.parse.urlencode({"name": NOME_CLIENTE, "limit": 10}))
    cliente = next((c for c in achados.get("data", []) if c.get("name") == NOME_CLIENTE and not c.get("deleted")), None)
    if cliente is None:
        if not args.cpf:
            sys.exit(f'o cliente "{NOME_CLIENTE}" ainda não existe: rode com --cpf <CPF ou CNPJ>')
        cliente = asaas.pedir("POST", "/customers", {
            "name": NOME_CLIENTE, "cpfCnpj": "".join(ch for ch in args.cpf if ch.isdigit()),
            "notificationDisabled": True, "externalReference": "smartcart",
        })
        print(f"cliente criado: {cliente['id']}")
    else:
        print(f"cliente já existia: {cliente['id']}")
    if not cliente.get("notificationDisabled"):
        asaas.pedir("PUT", f"/customers/{cliente['id']}", {"notificationDisabled": True})
        print("  notificações do cliente desligadas")

    # 3. token do webhook
    token = env.get("ASAAS_WEBHOOK_TOKEN")
    if not token:
        token = secrets.token_urlsafe(36)  # 48 caracteres, sem espaço
        with open(args.env, "a", encoding="utf-8") as f:
            f.write(f"\n# Token que o Asaas manda no webhook (gerado por tools/configurar_asaas.py)\nASAAS_WEBHOOK_TOKEN={token}\n")
        print("token do webhook gerado e guardado no .env")

    # 4. secrets das funções (arquivo temporário com aspas simples: o $ da chave não é interpretado)
    valores = {"ASAAS_API_KEY": env["ASAAS_API_KEY"], "ASAAS_BASE_URL": BASE,
               "ASAAS_CLIENTE_ID": cliente["id"], "ASAAS_WEBHOOK_TOKEN": token}
    fd, tmp = tempfile.mkstemp(suffix=".env")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            for k, v in valores.items():
                f.write(f"{k}='{v}'\n")
        r = subprocess.run(f'npx supabase secrets set --env-file "{tmp}" --remote={PROJETO} --yes',
                           shell=True, cwd=RAIZ, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if r.returncode != 0:
            sys.exit("falha ao gravar os secrets no Supabase:\n" + (r.stderr or r.stdout)[-600:])
    finally:
        os.remove(tmp)
    r = subprocess.run(f"npx supabase secrets list --remote={PROJETO} -o json", shell=True, cwd=RAIZ,
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    try:
        lista = json.JSONDecoder().raw_decode(r.stdout[r.stdout.index("["):])[0]
        resumos = {s["name"]: s.get("value") for s in lista}
    except ValueError:
        resumos = {}
    for k, v in valores.items():
        ok = resumos.get(k) == hashlib.sha256(v.encode()).hexdigest()
        print(f"  secret {k}: {'ok' if ok else 'NÃO CONFERE (veja npx supabase secrets list)'}")

    # 5. webhook
    url = env["SUPABASE_URL"].rstrip("/") + "/functions/v1/asaas-webhook"
    email = args.email or asaas.pedir("GET", "/myAccount").get("email")
    corpo = {"name": NOME_WEBHOOK, "url": url, "email": email, "enabled": True, "interrupted": False,
             "apiVersion": 3, "authToken": token, "sendType": "SEQUENTIALLY", "events": EVENTOS}
    existentes = asaas.pedir("GET", "/webhooks?limit=50").get("data", [])
    meu = next((w for w in existentes if w.get("name") == NOME_WEBHOOK), None)
    if meu:
        asaas.pedir("PUT", f"/webhooks/{meu['id']}", corpo)
        print(f"webhook atualizado: {meu['id']} -> {url}")
    else:
        novo = asaas.pedir("POST", "/webhooks", corpo)
        print(f"webhook criado: {novo['id']} -> {url}")
    outros = [w.get("name") for w in existentes if w.get("name") != NOME_WEBHOOK]
    if outros:
        print(f"  (outros webhooks da conta, não tocados: {', '.join(outros)})")


if __name__ == "__main__":
    main()
