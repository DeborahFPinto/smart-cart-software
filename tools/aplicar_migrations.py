#!/usr/bin/env python3
"""Aplica no projeto Supabase as migrations de supabase/migrations/ que ainda não foram aplicadas.

Usa `npx supabase db query --remote`, que passa pela API de gerenciamento do Supabase: basta ter feito
`npx supabase login` e `npx supabase link --project-ref <ref>`; NÃO precisa da senha do banco nem de Docker.
Cada migration roda numa transação junto com o registro em supabase_migrations.schema_migrations (o mesmo histórico
que o `supabase db push` usa). Se uma falhar, nada dela fica aplicado e o script para.

Uso (na raiz do repositório):
  python tools/aplicar_migrations.py            # mostra o que falta e aplica
  python tools/aplicar_migrations.py --listar   # só mostra
  python tools/aplicar_migrations.py --seed     # depois das migrations, roda também o supabase/seed.sql
  python tools/aplicar_migrations.py --testar   # depois de tudo, roda supabase/testes/regras.sql

Com a senha do banco funcionando, `npx supabase db push --remote` faz o mesmo.
"""
import argparse
import glob
import json
import os
import subprocess
import sys
import tempfile

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def supabase_query(*args):
    cmd = ["npx", "supabase", "db", "query", "--remote", *args]
    r = subprocess.run(cmd, cwd=RAIZ, capture_output=True, text=True, encoding="utf-8",
                       stdin=subprocess.DEVNULL, shell=(os.name == "nt"))
    saida = r.stdout + "\n" + r.stderr
    dados = None
    for texto in (r.stdout, r.stderr):          # o JSON vem no stdout; erros às vezes no stderr
        inicio = texto.find("{")
        if inicio >= 0:
            try:
                dados, _ = json.JSONDecoder().raw_decode(texto[inicio:])   # ignora o que vier depois do JSON
                break
            except json.JSONDecodeError:
                dados = None
    if dados is None and r.returncode == 0 and "--read-only" in args:
        raise RuntimeError("resposta do Supabase CLI sem JSON: " + saida[-400:])
    if r.returncode != 0 or (isinstance(dados, dict) and dados.get("_tag") == "Error"):
        erro = dados.get("error", {}).get("message") if isinstance(dados, dict) else saida[-800:]
        raise RuntimeError(erro or saida[-800:])
    return dados or {}


def versoes_aplicadas():
    try:
        dados = supabase_query("--read-only", "select version from supabase_migrations.schema_migrations")
    except RuntimeError as e:
        if "does not exist" in str(e):
            return set()
        raise
    return {linha["version"] for linha in dados.get("rows", [])}


def rodar_arquivo(caminho):
    supabase_query("--yes", "-f", caminho)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")   # acentos no terminal do Windows
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--listar", action="store_true", help="só lista as migrations pendentes")
    ap.add_argument("--seed", action="store_true", help="roda supabase/seed.sql no final")
    ap.add_argument("--testar", action="store_true", help="roda supabase/testes/regras.sql no final")
    args = ap.parse_args()

    arquivos = sorted(glob.glob(os.path.join(RAIZ, "supabase", "migrations", "*.sql")))
    aplicadas = versoes_aplicadas()
    pendentes = []
    for caminho in arquivos:
        base = os.path.basename(caminho)[:-4]
        versao, _, nome = base.partition("_")
        if versao not in aplicadas:
            pendentes.append((caminho, versao, nome))

    print(f"{len(arquivos)} migrations no repositório, {len(arquivos) - len(pendentes)} já aplicadas.")
    for _, versao, nome in pendentes:
        print(f"  pendente: {versao}_{nome}")
    if args.listar:
        return

    for caminho, versao, nome in pendentes:
        with open(caminho, encoding="utf-8") as f:
            sql = f.read()
        lote = ("begin;\n" + sql + "\n"
                "create schema if not exists supabase_migrations;\n"
                "create table if not exists supabase_migrations.schema_migrations "
                "(version text not null primary key, statements text[], name text);\n"
                f"insert into supabase_migrations.schema_migrations (version, name) values ('{versao}', '{nome}');\n"
                "commit;\n")
        with tempfile.NamedTemporaryFile("w", suffix=".sql", delete=False, encoding="utf-8") as tmp:
            tmp.write(lote)
        try:
            rodar_arquivo(tmp.name)
        except RuntimeError as e:
            sys.exit(f"ERRO em {versao}_{nome} (nada dela foi aplicado): {e}")
        finally:
            os.unlink(tmp.name)
        print(f"  aplicada: {versao}_{nome}")

    if args.seed:
        rodar_arquivo(os.path.join(RAIZ, "supabase", "seed.sql"))
        print("seed aplicado.")
    if args.testar:
        try:
            rodar_arquivo(os.path.join(RAIZ, "supabase", "testes", "regras.sql"))
        except RuntimeError as e:
            sys.exit(f"TESTE FALHOU: {e}")
        print("testes das regras: OK")


if __name__ == "__main__":
    main()
