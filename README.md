# SmartCart — Teste de leitura RFID (ESP32-3248S035C + YRM100 + tela)

Objetivo: provar que o ESP32 conversa com o módulo YRM100 e identifica tags (EPC + RSSI), **mostrando
tudo na tela do ESP32 em tempo real** (e no Serial Monitor quando a ligação deixar o USB livre).
Sem Wi-Fi, sem banco de dados.

## Conteúdo

| Arquivo | Para quê |
|---|---|
| `yrm100_teste/yrm100_teste.ino` | Sketch de teste (abrir na Arduino IDE) |
| `yrm100_teste/lcd_ui.h` | Tela (LovyanGFX): configuração do display ST7796 + layout |
| `yrm100_teste/yrm100_proto.h` | Protocolo do YRM100 (C++ puro, reaproveitável no firmware final) |
| `test/host_test.cpp` | Testa o protocolo no PC |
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

**Alternativa que mantém o USB livre (recomendada enquanto estiverem depurando):** tire só **5 V (VIN) e GND** do P1 e leve os dados para o conector P3: TXD do módulo → **GPIO35**, RXD do módulo ← **GPIO22**. Basta trocar no topo do `.ino`: `RFID_RX_PIN 35` e `RFID_TX_PIN 22`. O sketch muda sozinho para a UART2 e libera o Serial Monitor com todos os comandos. (A ordem dos pinos do P3 varia entre as fontes que consultei — GND/35/22/21; confira a serigrafia.)

### Alimentação
O módulo transmite em pulsos (até 26 dBm). Se o sketch avisar "BROWNOUT" no motivo do último reset (aparece na tela), reforce o capacitor perto do VCC do módulo (além dos 100 nF + 22 µF do esquemático) ou alimente o módulo direto do power bank com GND comum. Power banks também desligam sozinhos com consumo baixo (risco já listado no plano).

## 2. Como testar

1. Arduino IDE → instalar o pacote **esp32 (Espressif)** em *Gerenciador de Placas*.
2. *Gerenciador de Bibliotecas* → instalar **LovyanGFX** (autor lovyan03). Sem ela, defina `USE_LCD 0` no `.ino` para rodar sem tela.
3. Placa: **ESP32 Dev Module**. Abra `yrm100_teste/yrm100_teste.ino` (pasta e `.ino` com o mesmo nome; `lcd_ui.h` e `yrm100_proto.h` ficam ao lado).
4. **Com o fio TXD do módulo desligado**, grave via micro-USB (se falhar, segure BOOT ao iniciar). Depois religue o fio e dê reset.
5. Aproxime uma tag H9 a **5–15 cm da face da antena cerâmica**, paralela à antena, longe de metal.

**Na tela** (paisagem): barra superior com o estado do módulo (`OK 115200bd 20dBm SIMPLES`), "N tags detectadas", lista de até 4 tags (EPC, RSSI com barra colorida: verde ≥ −55 dBm, amarelo ≥ −70, laranja abaixo) e as últimas linhas do log (`[+]` entrou, `[-]` saiu, diagnósticos). Se o módulo não responder, a tela mostra "MODULO NAO RESPONDE" com a dica do que conferir, e o sketch tenta de novo a cada 5 s sozinho. O LED RGB pisca verde a cada tag nova (vermelho = falha).

Roteiro sugerido: (1) ver o módulo responder → (2) ler 1 tag → (3) afastar a tag e ver `[-]` → (4) 2–3 tags juntas → (5) variar potência e distância anotando RSSI (no modo UART2: `p15`, `p20`, `p26`; no modo UART0, mude `RFID_POWER_DBM` e regrave) → (6) testar dentro/perto do cesto metálico.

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
| Responde, mas nunca lê tag | Tag fora de alcance/orientação ruim/sobre metal; suba a potência (26 dBm); confira a região |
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

**Verificado no PC:** o protocolo gera exatamente os bytes dos manuais/repositórios e o parser recupera frames com ruído e checksum errado (`test/host_test.cpp`); o sketch compila e roda de ponta a ponta, **nos dois modos de ligação** (UART0 e UART2), em 6 cenários contra um YRM100 simulado (ligação ok, baud 9600, módulo sem energia, lixo na linha, módulo que liga depois, comandos do Serial Monitor): `test/sim/run_all.sh`. No modo UART0 o teste confirma que o sketch **nunca** escreve no Serial. O conteúdo desenhado na tela também é conferido (tags, RSSI, avisos) e uma prévia aproximada em PNG é gerada.

**Não verificado:** (1) a compilação com a toolchain real do ESP32 e com a **biblioteca LovyanGFX real** — usei uma versão mínima simulada, então nomes de campos da configuração do display podem precisar de ajuste na primeira compilação; (2) a aparência real da tela (fontes, cores, orientação — a prévia usa outra fonte); (3) o comportamento com o hardware. A primeira gravação é o teste definitivo; se algo falhar, mande a mensagem de erro de compilação ou uma foto da tela.
