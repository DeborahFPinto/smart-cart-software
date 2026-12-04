# SmartCart — Teste de leitura RFID (ESP32-3248S035C + YRM100 + tela)

Objetivo: provar que o ESP32 conversa com o módulo YRM100 e identifica tags (EPC + RSSI), **mostrando
tudo na tela do ESP32 em tempo real** (e no Serial Monitor quando a ligação deixar o USB livre).
Sem Wi-Fi, sem banco de dados.

## Conteúdo

| Arquivo | Para quê |
|---|---|
| `firmware/smartcart/smartcart.ino` | Sketch (abrir na Arduino IDE): só `setup()`/`loop()`; inclui os módulos abaixo |
| `firmware/smartcart/config.h` | Configuração (`#define`): pinos, potência, tempos, logs |
| `firmware/smartcart/estado.h`, `log.h`, `app.h`, `rfid.h` | Estado global; saída (tela, `#...`, `LOG`); telas e eventos do carrinho; protocolo/inventário do módulo |
| `firmware/smartcart/comandos_usb.h`, `diagnostico.h` | Comandos de texto (só bancada/UART2); motivo do reset e sonda do toque |
| `firmware/smartcart/lcd_ui.h` | Tela (LovyanGFX): configuração do display ST7796 + layout |
| `firmware/smartcart/yrm100_proto.h` | Protocolo do YRM100 (C++ puro, reaproveitável no firmware final) |
| `firmware/smartcart/catalogo.h`, `texto.h` | Catálogo de produtos: leitor do JSON da rota `/catalogo` e busca por EPC/id; tirar acentos (C++ puro) |
| `firmware/smartcart/catalogo_flash.h` | Carrega `/catalogo.json` da flash (LittleFS) ou o catálogo de reserva |
| `firmware/smartcart/rede.h`, `rede_wifi.h`, `api.h` | Wi-Fi e sincronização com a API (catálogo e status a cada 5 min), sem travar a leitura |
| `firmware/smartcart/segredos.exemplo.h` | Modelo do `segredos.h` (Wi-Fi, URL da API, token do carrinho; fora do git) |
| `firmware/smartcart/produtos.h` | Catálogo de reserva, **gerado** por `tools/gerar_produtos_h.py` a partir de `catalogo_reserva.json` |
| `tools/capturar_tags.py` | Lê as tags pela USB e monta `produtos.json` (EPC, nome, preço) |
| `test/host_test.cpp` | Testa o protocolo no PC |
| `test/carrinho_test.cpp` | Testa a lógica do carrinho no PC (agrupamento, remoção automática, ajuste manual) |
| `test/catalogo_test.cpp` | Testa o catálogo no PC (JSON válido/inválido, 1000 produtos e 4000 tags, troca com o carrinho cheio) |
| `test/api_test.cpp` | Testa no PC a parte da rede que não depende de Wi-Fi (agenda, status, tags sem cadastro) |
| `tools/analisar_lacunas.py` | A partir de uma gravação de leituras, simula a remoção automática para vários tempos |
| `test/sim/` | Roda o sketch + tela contra um YRM100 simulado (`run_all.sh`) e gera prévia aproximada da tela |

## 1. Ligação pelo conector P1 (VIN / TX / RX / GND) = GPIO1 e GPIO3

| YRM100 | ESP32-3248S035C (conector P1) |
|---|---|
| VCC | **VIN (5 V)** |
| EN | **5 V** (junto do VCC; pode manter o resistor de 10 kΩ do seu esquemático) |
| GND | GND |
| **TXD** do módulo | pino **RX** do P1 (GPIO3) |
| **RXD** do módulo | pino **TX** do P1 (GPIO1) |

- **TX e RX são cruzados.** Se a sequência do módulo (…TX, RX…) for ligada em linha reta na sequência do ESP (VIN, TX, RX, GND), TX vai com TX e nada funciona. Troque os dois fios (ou o adaptador precisa cruzar). Confira a serigrafia do módulo: nas suas duas figuras a ordem RXD/TXD é diferente.
- **5 V direto, sem divisor.** O VCC do módulo aceita 3,7–5 V (manual) e o EN pede > 1,5 V (pode ir ao VCC). A UART do módulo já é 3,3 V, igual à do ESP32: **não use divisor nos sinais TX/RX** (só atenuaria o sinal).

### Consequências de usar GPIO1/GPIO3 (UART0)
Pelo que consegui apurar, nada que danifique o hardware, mas há restrições práticas (não tenho o esquemático da placa):

1. **Serial Monitor / depuração por USB deixam de existir**: a UART0 é a mesma do chip USB-serial. Além de não ver nada, **qualquer `Serial.print` iria para o módulo como lixo**. O sketch já trata isso: neste modo ele **não imprime nada no USB** e mostra tudo na tela (a tela tem um log com as últimas linhas). Os comandos do Serial Monitor (`p26`, `m`, `d`…) ficam indisponíveis.
2. **Gravar o sketch com o módulo ligado atrapalha**: CH340 e módulo disputam a linha RX (GPIO3). **Desconecte o fio TXD do módulo (ou o módulo inteiro) para gravar** e reconecte depois.
3. A cada reset o ESP escreve o texto de boot (115200 baud) no GPIO1 → chega ao RXD do módulo. É ASCII (os frames do módulo começam em 0xBB), então ele ignora. Na Arduino IDE deixe *Tools → Core Debug Level = None* (padrão) para o core não escrever logs na UART0.
4. Se o PC estiver enviando dados à porta serial (monitor aberto escrevendo) enquanto o módulo responde, as linhas colidem. Feche o Serial Monitor.

**Esta é a ligação definitiva do projeto** (o diagrama eletrônico não muda). Para depurar sem o Serial Monitor, o firmware manda linhas `#LOG,<MODULO>,<texto>` (função `LOG(...)` em `log.h`, ligada por módulo em `config.h`) junto com os eventos `#ADD`/`#AUTO`...; veja no PC com `python tools/monitor_carrinho.py --porta COM16` (`--log REDE` filtra um módulo). *Só para bancada*, o firmware ainda aceita o módulo na UART2 (conector P3: TXD → GPIO35, RXD ← GPIO22, trocando `RFID_RX_PIN`/`RFID_TX_PIN` em `config.h`), o que libera o Serial Monitor e os comandos de texto; o simulador testa os dois modos.

### Alcance e potência (medido em 13/11/2026)
Com o firmware de diagnóstico (`RFID_EXPERIMENTO` no topo do `.ino` + `python tools/experimento_alcance.py --porta COM16 --reset`), 3 tags paradas a ~15, 35 e 70 cm, módulo alimentado pela USB do notebook:

| Potência | tag perto | tag média | tag a ~70 cm |
|---|---|---|---|
| 15 dBm | 39,1 leit/s | 16,2 | — |
| 18 dBm | 19,7 | 13,7 | 1,3 |
| **20 dBm** | 12,7 | 4,0 | **4,2** |
| 22 dBm | 7,7 | 1,3 | 0,5 |
| 24 dBm | 2,0 | 0,3 | ~0 |
| 26 dBm | 0,7 | 0,1 | — |

- **Mais potência leu MENOS**, e o RSSI das tags não subiu com a potência: acima de ~20 dBm o módulo não entrega a potência pedida (alimentação pela USB insuficiente; a USB do notebook chegou a desligar a porta durante os testes). Por isso o padrão é **20 dBm**.
- Região: o módulo é a versão **US** (na região EU não leu nada). Hardware `M100 26dBm V2.01`, firmware `V2.4.9`.
- Não fizeram diferença: inventário simples × contínuo, eco `#R` na linha do módulo, receptor mais sensível (comando 0xF0; padrão do módulo `02 06 00B0`).
- Próximo teste: alimentar o **VCC do módulo por um power bank / fonte 5 V ≥ 2 A** (GND comum com o ESP) e repetir a varredura (`RFID_EXPERIMENTO 2`). Se o problema for mesmo alimentação, 24–26 dBm devem passar a ler mais longe que 20.
- Logs: `medicoes/2026-11-13_alcance_diagnostico.log` e `medicoes/2026-11-13_alcance_potencia.log`.

### Alimentação
O módulo transmite em pulsos (até 26 dBm). Se o sketch avisar "BROWNOUT" no motivo do último reset (aparece na tela), reforce o capacitor perto do VCC do módulo (além dos 100 nF + 22 µF do esquemático) ou alimente o módulo direto do power bank com GND comum. Power banks também desligam sozinhos com consumo baixo (risco já listado no plano).

## 2. Como testar

1. Arduino IDE → instalar o pacote **esp32 (Espressif)** em *Gerenciador de Placas*.
2. *Gerenciador de Bibliotecas* → instalar **LovyanGFX** (autor lovyan03). Sem ela, defina `USE_LCD 0` no `.ino` para rodar sem tela.
3. Placa: **ESP32 Dev Module**, *Partition Scheme*: **Huge APP (3MB No OTA/1MB SPIFFS)** (a LittleFS do catálogo usa a partição "spiffs"; no arduino-cli: `--fqbn esp32:esp32:esp32:PartitionScheme=huge_app`). Abra `firmware/smartcart/smartcart.ino` (pasta e `.ino` com o mesmo nome; `lcd_ui.h` e `yrm100_proto.h` ficam ao lado).
4. **Com o fio TXD do módulo desligado**, grave via micro-USB (se falhar, segure BOOT ao iniciar). Depois religue o fio e dê reset.
5. Aproxime uma tag H9 a **5–15 cm da face da antena cerâmica**, paralela à antena, longe de metal.

**Na tela** (paisagem): barra superior com o estado do módulo (`OK 115200bd 26dBm SIMPLES`), "N tags detectadas", lista de até 4 tags (EPC, RSSI com barra colorida: verde ≥ −55 dBm, amarelo ≥ −70, laranja abaixo) e as últimas linhas do log (`[+]` entrou, `[-]` saiu, diagnósticos). Se o módulo não responder, a tela mostra "MODULO NAO RESPONDE" com a dica do que conferir, e o sketch tenta de novo a cada 5 s sozinho. O LED RGB pisca verde a cada tag nova (vermelho = falha).

Roteiro sugerido: (1) ver o módulo responder → (2) ler 1 tag → (3) afastar a tag e ver `[-]` → (4) 2–3 tags juntas → (5) variar potência e distância anotando RSSI (no modo UART2: `p15`, `p20`, `p26`; no modo UART0, mude `RFID_POWER_DBM` e regrave) → (6) testar dentro/perto do cesto metálico.

### Lógica do carrinho (`firmware/smartcart/carrinho.h`)
Potência **20 dBm** (`RFID_POWER_DBM`; ver "Alcance e potência") e **sem filtro de sinal**:

- **Adicionar:** basta a tag ser lida **uma vez**. Leituras seguidas da mesma tag não duplicam nada.
- **Agrupar:** tags do mesmo produto viram **uma linha com quantidade** (ex.: 2 leites = "Leite 1L  [−] 2 [+]"). Tag sem cadastro vira uma linha própria ("Tag XXXXXX", "R$ --").
- **Remoção automática:** uma tag do carrinho que fica `CART_AUSENCIA_MS` (padrão **10 s**, escolhido pela equipe em 26/11/2026) **sem nenhuma leitura** é considerada fora do cesto; a quantidade da linha cai 1 (e a linha some no 0). Se ela voltar a ser lida, volta ao carrinho. Desligue com `CART_AUTO_REMOVER 0`. O tempo ainda precisa ser validado: veja "Escolher o tempo da remoção automática" abaixo.
- **Ajuste manual (tela):** **[+]** / **[−]** mudam a quantidade (para leituras que falharam). **[−]** com quantidade 1 (ou **Remover item** no detalhe) pergunta "Remover do carrinho?" → **Sim** remove; não é preciso aproximar nada da antena.
- **Removido à mão, mas ainda no cesto:** se a tag continuar sendo lida, ela **não volta** (senão a remoção manual seria desfeita na leitura seguinte). Ela volta a valer depois de `CART_AUSENCIA_MS` sem leitura, ou seja, depois de sair do cesto. O pagamento aprovado faz o mesmo com o carrinho inteiro.
- **Nomes e preços:** vêm do catálogo (ver abaixo). As tags são agrupadas pelo **id do produto** do catálogo.

### Rede (`firmware/smartcart/rede.h`, `rede_wifi.h`)
- **Configurar:** copie `firmware/smartcart/segredos.exemplo.h` para `segredos.h` e preencha o Wi-Fi (2,4 GHz, WPA2-Personal), a URL da API e o id/token do carrinho (`python tools/novo_carrinho.py carrinho-01`). Sem `segredos.h` o firmware compila sem rede (`USE_REDE 0`).
- **Nunca trava a leitura (RNF08):** o Wi-Fi e o HTTPS rodam numa tarefa do FreeRTOS no **núcleo 0**; o `loop` (RFID, tela, toque) roda no núcleo 1 e só troca mensagens com ela por filas. Sem rede, o carrinho continua lendo, somando e respondendo ao toque; a tarefa tenta reconectar com espera crescente (1, 2, 4… até 60 s).
- **Catálogo (RF04):** ao ligar e a cada 5 min (`REDE_CATALOGO_MS`), `GET /catalogo?versao=<a que tem>`. Se mudou, a tarefa grava em `/catalogo.tmp`, valida, troca pelo `/catalogo.json` e entrega o catálogo pronto; a troca no `loop` é instantânea. Desligado sem Wi-Fi, o carrinho sobe com o último catálogo salvo.
- **Status:** ao ligar e a cada 5 min (`REDE_STATUS_MS`), `POST /status` com `bateria` (`null` até a fase 8), `fw` (`FW_VERSAO`) e até 20 EPCs lidos sem cadastro (aparecem em "Tags sem cadastro" no admin). Depois de uma falha, tenta de novo em 30 s.
- **Na tela:** ícone de Wi-Fi no cabeçalho (3 barras cheias = conectado; só o contorno = sem rede). No diagnóstico, a última linha mostra Wi-Fi, versão e origem do catálogo e há quanto tempo sincronizou.
- **Log:** `#LOG,REDE,...` (conexão, IP e sinal, catálogo baixado/em dia, status, falhas com o código HTTP). No modo UART0 os logs internos do Wi-Fi ficam desligados (iriam para a linha do módulo).
- **Limitação:** uma tag sem cadastro que já está no carrinho continua como "Tag XXXXXX" depois que o admin a cadastra; ela ganha nome e preço quando sair e voltar ao cesto.

### Pagamento PIX (`firmware/smartcart/pagamento.h`, fase 7)
- **Fluxo:** Finalizar → **Pagar com PIX** → "Gerando PIX..." (`POST /cobranca`) → QR de 256 px + valor **devolvido pelo servidor** + "Aguardando pagamento..." → consulta `GET /cobranca/{id}` a cada 3 s → "Pagamento aprovado!" por 3,5 s → carrinho vazio (as tags pagas ficam ignoradas até saírem do cesto). Contrato em `docs/API.md`.
- **Máquina de estados** em C++ puro (`OCIOSO → CRIANDO → AGUARDANDO → PAGO`, saídas `CANCELANDO`, `EXPIRADO`, `ERRO`), testada no PC em `test/pagamento_test.cpp`. Ela não fala com a rede nem desenha: recebe toque, resposta da rede, mudança no carrinho e tempo, e diz o que fazer (`app.h` executa).
- **Sessão:** UUID v4 com `esp_random()`, novo a cada finalização. "Tentar de novo" depois de erro de rede usa a **mesma** sessão (se a venda chegou a ser criada, o servidor devolve a mesma e não duplica); depois de `502`, de PIX expirado ou cancelado, sessão nova.
- **Cancelar** no QR → `DELETE /cobranca/{id}` e volta para a lista com o carrinho intacto ("Pagamento cancelado"). Cancelar enquanto gera o PIX espera a resposta e cancela a venda criada.
- **Carrinho congelado:** tag entrou ou saiu durante o pagamento → `DELETE` da cobrança e aviso "Carrinho mudou" (finalize de novo).
- **Erros, sem perder o carrinho:** sem Wi-Fi (falha na hora), timeout ou 5xx → "Sem conexao" com **Tentar de novo**/**Voltar**; três consultas seguidas sem resposta também; `502` → "Falha ao gerar o PIX"; `expirado` → "O PIX expirou" com **Gerar outro PIX**; `4xx` (valor mínimo, produto indisponível) → "Pagamento recusado" com a mensagem do servidor, só **Voltar**. Se o cancelamento não tiver resposta, o carrinho volta à lista mesmo assim (o PIX expira sozinho em 15 min).
- **Itens sem preço** (tag sem cadastro) bloqueiam o **Pagar com PIX**: tire-os do carrinho para pagar (senão sairiam sem ser cobrados).
- **`MODO_DEMO 1`** (em `config.h`; padrão `0`): volta o QR de demonstração e o botão **Simular pagamento**, sem cobrança. Sem `segredos.h` (`USE_REDE 0`) o carrinho fica sempre no modo de demonstração.
- **Log:** `#LOG,PAGAMENTO,...` (sessão, trocas de estado, código HTTP das falhas) e `#PAGO,<unidades>,<centavos>` quando o pagamento é aprovado.

### Catálogo (`firmware/smartcart/catalogo.h`)
- **De onde vem:** na inicialização o carrinho monta a LittleFS e lê `/catalogo.json`, no mesmo formato da rota `GET /catalogo` da API (`docs/API.md`). Se o arquivo não existir ou estiver estragado, usa o **catálogo de reserva** compilado no firmware (`produtos.h`). Quem grava o `/catalogo.json` é a rede (abaixo).
- **Tudo ou nada:** um JSON inválido, cortado ou acima dos limites é recusado inteiro e o catálogo anterior continua valendo. Tag de um produto que não está no catálogo é descartada (e contada no log).
- **Limites (RNF09):** 1000 produtos e 4000 tags. O catálogo cheio ocupa ~101 KB de RAM (produto: 40 bytes; tag: 16 bytes, EPC em binário) e a busca é binária por EPC e por id. O JSON é lido em fluxo (um byte de cada vez), sem carregar o arquivo inteiro na memória: o JSON cheio tem ~250 KB e a placa não tem PSRAM.
- **Nomes:** os acentos são tirados ao carregar (as fontes da tela só têm ASCII) e o nome é cortado em 30 caracteres.
- **Troca de catálogo com itens no carrinho:** as linhas guardam o id do produto; nome e preço passam a ser os do catálogo novo. Produto que saiu do catálogo aparece como "Indisponivel" e fica fora do total.
- **Memória na placa (03/12/2026):** com o catálogo de reserva (7 produtos, 456 bytes) o `#LOG,CATALOGO` mostrou **heap livre de 231 800 bytes** (~226 KB). Com o catálogo cheio (~101 KB) sobram ~125 KB, antes do Wi-Fi/HTTPS da fase 5.
- **Log:** a tela mostra `Catalogo (flash|reserva): versao N, P produtos, T tags` (e o motivo, se usou a reserva); o PC recebe `#LOG,CATALOGO,...` com o tamanho em bytes e o heap livre.
- **Atualizar a reserva:** `python tools/gerar_produtos_h.py --baixar` baixa o catálogo atual da API (URL e token do `segredos.h`) para `catalogo_reserva.json` e gera o `produtos.h`. Sem `--baixar`, gera a partir do `catalogo_reserva.json` (ou de um `produtos.json` no formato antigo, passado como argumento).
- **Preço mínimo:** todo produto custa pelo menos **R$ 5,00** (mínimo do PIX no Asaas); o gerador avisa se algum custar menos.

#### Escolher o tempo da remoção automática
Uma remoção falsa acontece quando um produto **parado** no cesto fica T segundos sem ser lido. Em vez de gravar o firmware com 5, 7 e 10 s, grave as leituras **uma vez** e simule todos os T no PC:
```
python tools/medir_rssi.py --porta COM16 --segundos 300 --csv medicoes/cesto_parado.csv   # produtos parados no cesto
python tools/analisar_lacunas.py medicoes/cesto_parado.csv --tempos 3 5 7 10 15
```
O script mostra, por tag, o maior intervalo sem leitura e quantas remoções falsas cada T teria causado. Escolha o menor T sem remoções falsas, com margem, e ajuste `CART_AUSENCIA_MS` no topo do `.ino`. Repita com o cesto metálico e com os produtos em posições ruins (deitados, uns sobre os outros).

**Gravar com o módulo em modo contínuo:** o módulo continua transmitindo enquanto o ESP grava e corrompe a gravação ("Serial data stream stopped"). Desconecte o USB, segure **BOOT**, conecte o USB, solte o BOOT e grave.

### Interface do carrinho (`firmware/smartcart/ui_carrinho.h`)
Tela de toque (GT911) no estilo caixa de supermercado, 480×320:

| Tela | O que tem | Botões |
|---|---|---|
| Lista | linhas "nome  [−] qtd [+]  subtotal" (a mais recente em cima), total e nº de itens; setas ▲▼ no rodapé quando há mais de 4 linhas | **[−]**, **[+]**, **Finalizar**; tocar no nome/preço abre o detalhe |
| Detalhe | nome, preço unitário, quantidade, subtotal, final do EPC, há quanto tempo foi adicionado | **< Voltar**, **Remover item** |
| Remover? | "Remover do carrinho?" + nome (aparece com [−] em quantidade 1 ou com **Remover item**) | **Cancelar** / **Sim** |
| Finalizar | resumo da compra (com `MODO_DEMO 1`: QR **de demonstração**) | **< Voltar**, **Pagar com PIX** (desligado com item sem preço; demo: **Simular pagamento**) |
| Pagamento | "Gerando PIX..." → QR + valor + "Aguardando pagamento..." → "Cancelando..."; ou erro / PIX expirado | **Cancelar**; no erro: **< Voltar**, **Tentar de novo** / **Gerar outro PIX** |
| Pagamento aprovado | some sozinha em 3,5 s e esvazia o carrinho | — |
| Diagnóstico | a tela antiga (leituras, RSSI, log) — toque no status "● RFID" no canto superior direito | **< Voltar** |

Cada toque é ecoado como `#T,<x>,<y>` (aparece no `tools/monitor_carrinho.py`). Se o toque sair espelhado/girado em relação ao desenho, ajuste `TOUCH_OFFSET_ROTATION` (0–7) em `lcd_ui.h`. O GT911 é lido sempre pelo I2C (`pin_int = -1`): com o INT ligado a LovyanGFX só lê quando o GPIO21 está em 0 — suspeita de por que o toque não respondia no 1º teste. Na inicialização o sketch varre o I2C e manda `#TOUCH,I2C,<endereços>` a cada 5 s (5D ou 14 = GT911 encontrado). Itens sem cadastro aparecem como "Tag XXXXXX" e "R$ --" e ficam fora do total (marcados com `*`).

### Cadastrar tags pelo PC (`tools/capturar_tags.py`)
O sketch manda para o PC uma linha `#TAG+,<EPC>,<RSSI>` quando uma tag entra e `#TAG-,<EPC>,<leituras>,<RSSI máx>` quando sai (e `#READY,<baud>,<dBm>` ao ficar pronto). Funciona **nos dois modos**: no UART0 as linhas saem pelo GPIO1, que chega ao PC e também ao módulo — são só ASCII, sem 0xBB, então o módulo as descarta como o texto de boot (desligue com `UART0_ECHO 0` se suspeitar de interferência).

```
python3 tools/capturar_tags.py --interativo     # aproxime cada produto e digite nome e preço
python3 tools/capturar_tags.py                  # só registra os EPCs; preencha produtos.json depois
```
Abrir a porta não reinicia o ESP32. No Linux o usuário precisa estar no grupo `dialout`.

### Ajustes da tela (topo do `.ino`)
Não consegui validar a tela real; estes parâmetros cobrem os problemas mais prováveis:

| Sintoma | Ajuste |
|---|---|
| Vermelho e azul trocados | `LCD_RGB_ORDER` 0 ↔ 1 |
| Cores invertidas (fundo claro) | `LCD_INVERT` 0 ↔ 1 |
| Tela de cabeça para baixo | `LCD_ROTATION` 1 ↔ 3 |
| Texto espelhado | `LCD_ROTATION` 5 ou 7 |
| Tela branca / sem imagem | confira que instalou a LovyanGFX; reduza `freq_write` em `lcd_ui.h` (40 MHz → 27 MHz) |

## 3. Se o módulo não responder

| Sintoma | Causa provável |
|---|---|
| "Nenhum byte no RX" | Módulo sem 5 V/GND comum, EN baixo, **TX/RX não cruzados**, ou GPIOs diferentes dos `#define` |
| "Bytes invalidos" | Baud diferente (o sketch já varre 115200/9600/57600/38400/19200), GND sem referência, fio longo/ruidoso |
| Responde, mas nunca lê tag | Tag fora de alcance/orientação ruim/sobre metal; confira a região; **potência alta demais para a alimentação** (ver "Alcance e potência") |
| Lê tag e o ESP reinicia | Brownout (ver Alimentação) |
| Módulo "some" depois de um tempo | Sleep automático; o sketch já o desliga (comando 0x1D = 0) |

No modo UART2 use o Serial Monitor (115200): `h` lista os comandos; `d` mostra o dump hexadecimal bruto TX/RX; `s` estatísticas (erros de checksum etc.).

## 4. O que foi aproveitado dos repositórios

| Repositório | Uso |
|---|---|
| **yrm100lib** (C, Linux) | Melhor referência do protocolo (frames, checksum, parser, testes) + PDF/DOCX do fabricante. Depende de porta serial POSIX/Windows → a lógica foi **reimplementada** em `yrm100_proto.h` |
| **uhf_rfid** (Flipper Zero) | Tabela de comandos prontos e fluxo "single poll"; depende da API do Flipper → só referência. Confirma 115200 baud |
| **rfid-m100** (Python) | Constantes de comandos/região; só PC. Envia um terminador `0A 0D` que o protocolo do fabricante não exige — não foi usado |
| **YRM100_UHF_Toolkit** (Android) | RSSI como byte com sinal e **suavização EMA** (0,7 antigo + 0,3 novo): útil depois para o RNF04. O resto é app de calibração de armazém, fora do escopo |
| **yrm100** (ROS/ImGui) | Depende de ROS/Boost/OpenGL; nada aproveitável diretamente |

Pegadinhas nos materiais: (a) o "Quick use" rotula `07 D0` como 26 dBm, mas o protocolo completo diz unidade de 0,01 dBm: `07 D0` = **20 dBm**, 26 dBm = `0A 28` (o código segue o protocolo completo); (b) sem tag o módulo responde erro `0x15` — é normal; (c) a região padrão é **US** (902–928 MHz); para o produto final confira os canais permitidos pela Anatel.

## 5. O que foi (e o que não foi) verificado

**Verificado no PC:** o protocolo gera exatamente os bytes dos manuais/repositórios e o parser recupera frames com ruído e checksum errado (`test/host_test.cpp`); o sketch compila e roda de ponta a ponta, **nos dois modos de ligação** (UART0 e UART2), em 14 cenários contra um YRM100 simulado (ligação ok, baud 9600, módulo sem energia, lixo na linha, módulo que liga depois, comandos do Serial Monitor, carrinho com leitura intermitente e remoção automática, interface de toque com +/−, catálogo da flash com troca de catálogo, arquivo estragado → reserva, rede com catálogo/status/Wi-Fi caindo, com um transporte de mentira, e o pagamento PIX: caminho feliz, cancelar, carrinho mudando, sem rede, 502, expirado, 409 e item sem preço): `test/sim/run_all.sh` (no Windows: `CXX="python -m ziglang c++" bash test/sim/run_all.sh`). A lógica do carrinho, o catálogo e a parte da rede sem Wi-Fi têm testes próprios em `test/carrinho_test.cpp`, `test/catalogo_test.cpp`, `test/api_test.cpp` e `test/pagamento_test.cpp`. Em 12/11/2026 o sketch também foi compilado com a toolchain real do ESP32 (core 3.3.12) e a LovyanGFX real. No modo UART0 o teste confirma que o sketch **nunca** escreve no Serial. O conteúdo desenhado na tela também é conferido (tags, RSSI, avisos) e uma prévia aproximada em PNG é gerada.

**Não verificado:** (1) a compilação com a toolchain real do ESP32 e com a **biblioteca LovyanGFX real** — usei uma versão mínima simulada, então nomes de campos da configuração do display podem precisar de ajuste na primeira compilação; (2) a aparência real da tela (fontes, cores, orientação — a prévia usa outra fonte); (3) o comportamento com o hardware. A primeira gravação é o teste definitivo; se algo falhar, mande a mensagem de erro de compilação ou uma foto da tela.
