// Modelo dos segredos do carrinho. COPIE este arquivo para "segredos.h" (na mesma pasta) e preencha.
// O segredos.h está no .gitignore: ele NUNCA vai para o git. Aqui só valores fictícios.
#pragma once

// Wi-Fi do carrinho: rede 2,4 GHz com senha comum (WPA2-Personal). Eduroam não funciona.
#define WIFI_SSID "nome-da-rede"
#define WIFI_SENHA "senha-da-rede"

// Endereço base das Edge Functions do Supabase (sem barra no final).
#define API_URL "https://SEU-PROJETO.supabase.co/functions/v1/carrinho"

// Identificação deste carrinho. Gere com: python tools/novo_carrinho.py carrinho-01
#define CARRINHO_ID "carrinho-01"
#define CARRINHO_TOKEN "cole-aqui-o-token-gerado"
