#!/usr/bin/env bash
# Publica o admin (PWA) na VPS: build local + rsync dos arquivos para o Nginx.
#   VPS=root@169.58.102.121 bash tools/publicar_admin_vps.sh
# Precisa de acesso SSH por chave à VPS. Não reinicia nada: o Nginx serve os arquivos novos na hora
# e o PWA aberto nos celulares se atualiza sozinho (service worker).
set -euo pipefail
VPS="${VPS:?defina VPS=usuario@servidor}"
DESTINO="${DESTINO:-/var/www/smartcart-admin}"

cd "$(dirname "$0")/../admin"
npx ng build
# --delay-updates: os arquivos novos só entram no lugar no fim (ninguém pega uma versão pela metade)
rsync -az --delete-after --delay-updates --chmod=D755,F644 dist/admin/browser/ "$VPS:$DESTINO/"
echo "Publicado em $VPS:$DESTINO"
