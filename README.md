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
| `tools/capturar_tags.py` | Lê as tags pela USB e monta `produtos.json` (EPC, nome, preço) |
| `test/host_test.cpp` | Testa o protocolo no PC |
| `test/carrinho_test.cpp` | Testa a lógica do carrinho no PC (agrupamento, remoção automática, ajuste manual) |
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
3. Placa: **ESP32 Dev Module**. Abra `firmware/smartcart/smartcart.ino` (pasta e `.ino` com o mesmo nome; `lcd_ui.h` e `yrm100_proto.h` ficam ao lado).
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
- **Removido à mão, mas ainda no cesto:** se a tag continuar sendo lida, ela **não volta** (senão a remoção manual seria desfeita na leitura seguinte). Ela volta a valer depois de `CART_AUSENCIA_MS` sem leitura, ou seja, depois de sair do cesto. O pagamento ("Simular pagamento") faz o mesmo com o carrinho inteiro.
- **Nomes e preços:** preencha `produtos.json` e rode `python3 tools/gerar_produtos_h.py` para gerar `firmware/smartcart/produtos.h` (provisório; no produto final a base fica na flash e é sincronizada por Wi-Fi). Para **agrupar** tags num produto, dê o mesmo `"sku"` às entradas: `{"epc": "...", "nome": "Leite 1L", "preco": 5.49, "sku": "LEITE-1L"}`. Sem `"sku"`, cada tag é um produto.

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
| Finalizar | total + QR **de demonstração** (não é PIX; o código real virá do backend) | **< Voltar**, **Simular pagamento** |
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

**Verificado no PC:** o protocolo gera exatamente os bytes dos manuais/repositórios e o parser recupera frames com ruído e checksum errado (`test/host_test.cpp`); o sketch compila e roda de ponta a ponta, **nos dois modos de ligação** (UART0 e UART2), em 8 cenários contra um YRM100 simulado (ligação ok, baud 9600, módulo sem energia, lixo na linha, módulo que liga depois, comandos do Serial Monitor, carrinho com leitura intermitente e remoção automática, interface de toque com +/−): `test/sim/run_all.sh` (no Windows: `CXX="python -m ziglang c++" bash test/sim/run_all.sh`). A lógica do carrinho tem testes próprios em `test/carrinho_test.cpp`. Em 12/11/2026 o sketch também foi compilado com a toolchain real do ESP32 (core 3.3.12) e a LovyanGFX real. No modo UART0 o teste confirma que o sketch **nunca** escreve no Serial. O conteúdo desenhado na tela também é conferido (tags, RSSI, avisos) e uma prévia aproximada em PNG é gerada.

**Não verificado:** (1) a compilação com a toolchain real do ESP32 e com a **biblioteca LovyanGFX real** — usei uma versão mínima simulada, então nomes de campos da configuração do display podem precisar de ajuste na primeira compilação; (2) a aparência real da tela (fontes, cores, orientação — a prévia usa outra fonte); (3) o comportamento com o hardware. A primeira gravação é o teste definitivo; se algo falhar, mande a mensagem de erro de compilação ou uma foto da tela.
