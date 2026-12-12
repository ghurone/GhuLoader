# Como o lançador funciona

O lançador é o `MDI.BIN` que o firmware carrega de `TECTOY/SYS`. Ele mostra os jogos do cartão, carrega o escolhido na SDRAM e entrega o console a ele, contornando os defeitos descritos nas outras páginas.

## Arquivos no cartão

| Caminho | Conteúdo | Quem cria |
|---|---|---|
| `TECTOY/SYS/MDI.BIN` | o lançador | configurador (do release no GitHub) ou `make` em `lancador/` |
| `TECTOY/ORIGINAL/` | o menu que estava em `TECTOY/SYS` antes | configurador |
| `TECTOY/ROM/<pastas>/` | as ROMs (`.bin`, `.md`, `.gen`, `.smd`) | você ou o configurador |
| `TECTOY/CAPAS/<pasta>/<jogo>.CAP` | imagem do jogo, pronta para a VRAM | configurador |
| `TECTOY/CAPAS/fita.json` | escolhas feitas no configurador | configurador |
| `TECTOY/CHEATS/<pasta>/<jogo>.CHT` | lista de cheats | configurador |
| `TECTOY/PATCH/<pasta>/<jogo>.PAT` | patches de save e de DMA | configurador |
| `TECTOY/SAVE/RKSAVES.BIN` | saves e opções de todos os jogos | configurador |

`<pasta>` é o caminho dentro de `TECTOY/ROM`, e `<jogo>` é o nome da ROM sem a extensão. O nome do arquivo pode ter até 127 bytes em UTF-8; o maior do No-Intro de Mega Drive tem uns 90. Cada pasta mostra até 250 itens. O lançador não cria arquivos, só reescreve setores de arquivos que já existem; por isso o `RKSAVES.BIN` nasce no PC.

## Navegar na lista

O menu roda a cerca de 9 MHz e desenha o texto pixel a pixel, e cada setor do cartão custa perto de 1,3 ms. Para a lista andar sem travar:

- Ao abrir uma pasta, o lançador lê a pasta de ROMs e a pasta de capas correspondente uma vez e guarda onde cada ROM e cada `.CAP` começam no cartão. A capa é ligada à ROM por uma conta de 32 bits sobre o nome sem a extensão.
- Quando o cursor para por 8 quadros, o lançador lê o cabeçalho da ROM (1 setor) e a capa (16 setores) direto desses lugares, sem procurar nas pastas, e desenha o título grande junto com a capa. Antes disso, um jogo no fim de uma pasta grande custava cerca de 90 setores e um segundo de processador para achar os dois arquivos.
- Cada linha da lista leva perto de um quadro. A linha do cursor sai primeiro, e as outras esperam se o controle já pediu outro movimento: dá para folhear várias páginas sem esperar cada uma.
- Os apertos que chegam enquanto o menu desenha ou lê o cartão ficam guardados e são atendidos na volta seguinte do laço.

## Do menu ao jogo

1. A ROM vai do cartão para a SDRAM pela janela em `$400000`. O jogo fica 384 KB depois do começo do menu, alinhado em 64 KB: com o menu em `$020000`, em `$080000`. Uma ROM `.smd` (intercalada) é convertida durante a cópia. Cabem ROMs de até 7,5 MB.
2. Se houver `.PAT` para essa ROM, ele é aplicado. O lançador confere o código do cartucho (`$180`) e o checksum (`$18E`) antes, e acerta o checksum do cabeçalho depois, para o jogo que confere a própria soma continuar passando.
3. O código que fica dentro do jogo (`comum/residente.s`) é copiado para `$4F0000` do espaço dele, o save volta do cartão para a SDRAM e os cheats são aplicados.
4. `jogo_iniciar` grava os clocks fiéis (68000 `$0503`, Z80 `$0507`, PSG `$0078`, FM `$261F` ou o valor da lista para jogos com voz), zera o bit 0 do `$B0101E` para o DMA fill funcionar, aplica as opções do jogo e prepara portas, Z80 e PSG como o menu da Tectoy.
5. A rotina de salto (`comum/salto.s`) roda de uma cópia em `$FF70C4`, como na Tectoy: grava `SYS_MODE = $04`, `JumpCtrl = 9` e `68K_END` apontando para o jogo. Depois solta o Z80 por uns 2 ms para ele ler um byte pela janela do banco, o que cura o DMA vindo da SDRAM ([video-e-dma.md](video-e-dma.md)). Por fim zera a RAM, menos ela mesma, e salta para o endereço do vetor de início do jogo.

Jogos maiores que 4,8 MB carregam sem o passo 3 (sem save, cheats e ganchos), porque o espaço a partir de `$4E0000` é usado pelo lançador:

| Endereço no espaço do jogo | Uso |
|---|---|
| `$4E0000` | cópia da RAM do jogo enquanto o save vai para o cartão |
| `$4F0000` | `linha_a.s` e o vigia |
| `$4F1000` | dados do vigia |
| `$4F1800` | estado do EEPROM imitado |
| `$4F2000` | tabela de instruções do `linha_a.s` |
| `$4F4000` | memória do EEPROM imitado (até 8 KB) |
| `$4F6000-$4F6FFF` | pilha do `linha_a.s`; em `$4F7000`, a pilha do jogo; em `$4F7010`, os registradores do jogo enquanto o save vai para o cartão |
| `$4F8000` | SRAM fora do lugar, em jogos de mais de 2 MB |

O `linha_a.s` e o vigia não usam a pilha do jogo além dos 6 bytes que o 68000 empilha na exceção. Alguns jogos rodam com pilhas pequenas: as tarefas do Comix Zone têm uns 100 bytes, e a versão 1.1.2, que guardava ali os 15 registradores, estourava a pilha e travava o jogo na tela do primeiro episódio.

## Save

O RK2500 ignora escrita de byte na SDRAM, e quase todo jogo grava o save byte a byte. O lançador troca essas instruções em três passos:

1. No PC, o analisador (`configurador/analisar_sram.py`) desmonta a ROM e acha cada instrução que pode escrever um byte na faixa da SRAM declarada no cabeçalho. Cada uma vai para o `.PAT` já decodificada.
2. Na carga, cada instrução vira um código de linha A (`$Axxx`, onde `xxx` é a posição na tabela), e o vetor 10 do jogo passa a apontar para o `linha_a.s`.
3. Quando o jogo executa uma delas, o 68000 desvia para o `linha_a.s`, que refaz a instrução: calcula os endereços, faz a operação num registrador para as flags saírem certas e, na faixa da SRAM, troca a escrita de byte por leitura e escrita de word. Fora da faixa é um byte normal, então uma instrução que também escreve na RAM continua certa.

Jogos que gravam a SRAM com words funcionam sem patch, porque o RK2500 aceita escrita de word. Mesmo assim, o analisador põe no `.PAT` as escritas de word (`move` e `clr`) da função onde aparece o endereço da SRAM, como operações 19 e 20. O `linha_a.s` faz a mesma escrita e avisa o vigia, e o save vai para o cartão logo depois que o jogo salva. Escritas de word em funções chamadas por essa ficam de fora: uma rotina de cópia usada pelo jogo todo passaria a gerar uma exceção a cada word.

Em jogos de mais de 2 MB, a ROM ocupa `$200000`, e o `$A130F1` troca ROM e SRAM nessa faixa. O residente guarda a SRAM em `$4F8000` enquanto ela está fora do lugar.

### EEPROM

Alguns jogos salvam num EEPROM serial (24C01 a 24C65), falando I2C com ele por dois pinos que aparecem num endereço de `$200000-$3FFFFF`. No RK2500 esse endereço é só SDRAM, então o lançador imita o chip:

1. O configurador reconhece o jogo pelo código do cartucho, com a lista de jogos, placas e chips do Genesis Plus GX (`configurador/eeprom.py`). O `.PAT` (versão 3) traz os bits de cada pino e o tipo do chip, e as escritas de byte e de word que o analisador acha nos pinos.
2. Cada escrita nos pinos passa pelo `linha_a.s`, que anda um passo no protocolo: START e STOP com o SCL alto, um bit em cada borda do SCL, o ACK no nono pulso e a volta do endereço na página de escrita.
3. O bit que o chip devolveria no SDA fica gravado, em word, no próprio endereço dos pinos. Assim as leituras do jogo saem certas sem patch.
4. A memória do chip fica em `$4F4000` do espaço do jogo, e o estado em `$4F1800`. O save vai para o `RKSAVES.BIN` como o de SRAM, e o vigia grava quando um byte da memória do chip muda.

Funcionam as placas Sega (SCL no bit 1, SDA no bit 0), EA (bits 6 e 7) e Acclaim de 16 Mbit (SCL no bit 1, SDA escrito no bit 0 e lido no bit 1). As placas Acclaim de 32 Mbit e Codemasters ainda não: na primeira o chip só aparece depois de uma troca de banco com a ROM, e na segunda a leitura passa pelo J-Cart. O teste em `teste_linha_a/` confere o protocolo com oito combinações de placa e chip.

O vigia faz o save chegar ao cartão sem esperar o Reset. O VBlank do jogo passa por ele. Quando a SRAM para de mudar por 30 quadros, o vigia guarda a RAM do jogo, mapeia o lançador de volta e o lançador grava o save no `RKSAVES.BIN`. Depois a RAM volta e o jogo segue. Nos jogos que gravam com words, ele também soma a SRAM aos pedaços, 64 words por quadro depois do VBlank do jogo, para pegar as escritas que o `.PAT` não tem. Depois de cada gravação, a soma recomeça do que foi para o cartão. Os cheats de RAM também são reescritos pelo vigia, a cada quadro.

Para gravar no cartão, o lançador guarda uma cópia de si mesmo em `+$700000` e as somas de cada bloco de 1 KB, e conserta os blocos que a gravação estraga antes de voltar a executá-los ([cartao-sd.md](cartao-sd.md)).

## Reset

O Reset reinicia o firmware, que recarrega o `MDI.BIN` e apaga a RAM, mas não a SDRAM. Antes do salto, o lançador deixa um bilhete na SDRAM, em `$1FE00` depois do começo do menu. É por isso que o `MDI.BIN` tem 124 KB: o firmware não sobrescreve o bilhete ao recarregá-lo.

Na volta, o lançador acha o bilhete, confere se a imagem do jogo continua igual, regrava o residente se o boot o alterou, grava um save pendente e inicia o jogo de novo, sem reler a ROM do cartão. Segurando Start durante o Reset, ele vai para o menu.

## Ganchos de DMA

Para o defeito do Z80 lendo a ROM durante um DMA ([video-e-dma.md](video-e-dma.md)), o `configurador/analisar_dma.py` acha a instrução que dispara cada DMA da ROM. Ela entra no `.PAT` como operação 17 (`move.w`) ou 18 (`move.l`), e o `linha_a.s` faz o mesmo `move` com o barramento do Z80 pedido e confirmado. O Neto fazia isso à mão em cinco jogos.

Cada DMA com gancho passa por uma exceção, então o gancho só entra onde faz falta: quando o programa do Z80 do jogo grava o banco (`$6000`) para ler a ROM, e a função que dispara o DMA não pede o barramento do Z80 por conta própria. Nas 39 ROMs do cartão da Tectoy, isso deixa 13 jogos e 45 disparos com gancho.

## Opções por jogo

O botão C abre as opções do jogo: região (automática, Japão, Américas ou Europa), save ligado ou desligado, a lista de cheats e as opções avançadas. As opções ficam na entrada do jogo no `RKSAVES.BIN`, e o configurador mostra e muda as mesmas.

As opções avançadas são os clocks que o Neto mudava por jogo ([clocks-e-som.md](clocks-e-som.md)):

| Opção | Registrador | Faixa |
|---|---|---|
| 68000 | `$B0001A` = `$0n03` | n de 0 (117%) a 9 (90%); 5 é o fiel |
| Z80 | `$B00012` = `$0n07` ou `$0008` | n de 0 (107%) a 9 (95%), e depois o `$0008` (94%), o mais lento que o Neto usa (só no Wonder Boy in Monster World); 5 é o fiel |
| Timers do YM | byte baixo do `$B01054` | `$14` a `$28`; o automático é `$1F` ou o valor da lista de jogos com voz |

A porcentagem sai da fórmula do registrador, com o valor fiel a 100%. Nos valores medidos ela erra no máximo 0,6 ponto ($0303 dá 106,6% e aparece como 106%).

As opções são um long: bits 0 e 1, a região; bit 3, sem save; bits 4 a 7, o n do 68000 mais 1; bits 8 a 11, o n do Z80 mais 1 (11 é o `$0008`); bits 12 a 17, o byte do YM. Zero em cada campo é o padrão. O bit 2 é o "68000 rápido" de versões antigas, lido como n = 0.

## Formatos

Todos os números são big-endian, como o 68000 lê.

### `.PAT`

| Posição | Conteúdo |
|---|---|
| 0 | `"FPAT"`, versão (1 ou 2), número de entradas |
| 8 | código do cartucho (14 bytes, de `$180`) e checksum (de `$18E`) |
| 24 | versões 2 e 3: fim da faixa da SRAM que o `$A130F1` troca com a ROM (long) e um long livre |
| 32 | só na versão 3 (EEPROM): bits do SCL, do SDA escrito e do SDA lido, 1 se só o byte ímpar chega ao chip, bits de endereço (7, 8 ou 16), um byte livre, tamanho − 1 e página − 1 (words) e 6 bytes livres |
| 24, 32 ou 48 | por entrada: endereço (long), word original (para conferir) e o descritor de 16 bytes do `linha_a.s` |

O descritor tem a operação (byte 0), o tamanho da instrução original em bytes (byte 1), modo e registrador da fonte (bytes 2 e 3; 8 é valor em registrador e 9 é sem fonte), modo e registrador do destino (bytes 4 e 5) e as words de extensão da instrução original a partir do byte 6.

### `.CHT`

| Posição | Conteúdo |
|---|---|
| 0 | `"FCHT"`, versão (1), número de cheats (até 128) |
| 8 | 16 bytes, um bit por cheat ligado (`$80` do byte 0 é o cheat 0) |
| 24 | por cheat: número de códigos (mais `$80` se veio de Action Replay), tamanho da descrição, a descrição em UTF-8 completada até par e os códigos, 6 bytes cada: `tipo << 24 \| endereço` (long) e valor (word). Tipo 0 é word na ROM, 1 byte na ROM, 2 word na RAM, 3 byte na RAM |

O arquivo tem até 4 KB. As listas vêm do libretro-database.

### `.CAP`

| Posição | Conteúdo |
|---|---|
| 0 | `"FITA"` |
| 4 | versão (2), tipo (0 capa, 1 tela do jogo, 2 tela de título), largura e altura em blocos de 8×8 |
| 8 | número de paletas (3), 0 |
| 10 | as paletas, 16 cores do Mega Drive cada (a cor 0 não é usada) |
| | o mapa: 1 byte por bloco com a paleta dele, completado até par |
| | os blocos: 32 bytes cada, 4 bits por pixel, cores 1 a 15 |

A capa tem 104×144 pixels; as telas de jogo e de título, 104×72.

### `RKSAVES.BIN`

O arquivo é uma fila de blocos iguais, e o lançador conta os blocos pelo tamanho dele. Cada bloco tem:

- setores 0 a 31: o diretório, com 256 entradas de 64 bytes;
- depois: 256 gavetas de 32 KB, na ordem das entradas.

O configurador cria o arquivo com 4 blocos (1024 jogos, uns 33 MB). O botão Mais 256 lugares, na janela Saves, acrescenta um bloco no fim. Um arquivo de antes, com um bloco só, continua valendo.

Cada entrada tem a marca `"RKSV"` (long), a chave do jogo (48 bytes: o código do cartucho de `$180`, o checksum de `$18E` e o nome internacional de `$150`), o tamanho do save (long; 0 quando só há opções), uma soma (long) e as opções do jogo (long). A SRAM fica guardada como aparece no espaço do jogo.
