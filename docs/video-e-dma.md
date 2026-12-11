# Vídeo e DMA

## Saída de vídeo

O menu da Tectoy de 2017 entra sempre em PAL-M: o modo está fixo no código. Os outros modos existem no firmware, mas nunca são usados.

| Modo | `$B01000` | `$B01006` | `$B01008` | `$B01018` | `$B01014` | `$B0101A` |
|---|---|---|---|---|---|---|
| PAL-M (o usado) | `$0425` | `$00` | `$FF07` | `$1C` | `$33` | `$122` |
| NTSC | `$0420` | `$00` | `$FF07` | `$1C` | `$33` | `$122` |
| PAL 50 Hz | `$04A6` | `$20` | `$FF0D` | `$35` | `$33` | `$12C` |
| LCD (portátil) | `$03A0` | | | `$15` | | |

O Neto usa `$04A0` para NTSC e, em PAL, não muda `$B01008` nem `$B0101A`.

O VDP não tem o modo 4 do Master System. Com o bit M5 do registrador 1 desligado, ele continua desenhando no modo 5: um tile de teste saiu no formato de 4 bits por pixel do Mega Drive, não no formato planar do modo 4. Jogos de Master System não rodam.

## DMA fill e o `$B0101E`

O boot liga o bit 0 do `$B0101E`. Com ele em 1, o DMA fill do VDP (registrador 23 = `$80`) quase não grava; com 0, funciona como no original. A cópia por DMA e as escritas do 68000 não mudam. Esse é o defeito do Contra: Hard Corps, que preenche a tabela de scroll do fundo com DMA fill: com o bit ligado, o fundo da fase acompanha o personagem. Ninguém sabe por que o boot liga esse bit.

## DMA vindo da SDRAM

Depois que o console liga, o DMA do 68000 para o VDP com origem na SDRAM (a "ROM" do jogo) repete words: cada word ímpar chega com o valor da word par anterior, e uns 256 de cada 512 saem errados. DMAs curtos, de umas 16 words, quase sempre escapam. Com origem na RAM do 68000, o DMA sai sempre certo.

O defeito some de vez na primeira vez que o Z80 lê um byte qualquer pela janela do banco (`$8000-$FFFF`). A partir daí, o DMA da SDRAM sai certo, mesmo com o Z80 parado, em reset ou recarregado com outro programa. O 68000 gravar o banco (`$A06000`), escrever no YM ou ler a ROM byte a byte não tem o mesmo efeito.

Não fazem diferença: o endereço da instrução que dispara o DMA (até disparando da RAM), esperas ou acessos depois do disparo, o bit 0 do `$B0101E`, limpar a VRAM antes, a ordem de escrita dos registradores do VDP e o tamanho a partir de umas 64 words. A leitura da VRAM pela CPU está certa: o DMA grava errado de fato.

Quase todo jogo comercial escapa sem perceber, porque o driver de som lê a ROM pelo banco logo no começo. O menu da Tectoy toca sample pelo Z80, e o Neto Boot Loader roda um programa no Z80 que lê 20 bytes da ROM e não faz nada com eles. Os jogos feitos com o SGDK carregam paletas e tiles antes de o som tocar, e sem essa leitura saem com a paleta padrão do SGDK (vermelha) e tiles errados.

Não se sabe que estado essa primeira leitura acerta no chip, nem se o Reset desfaz.

## Z80 lendo a ROM durante um DMA

Esse é outro defeito, que continua mesmo depois da leitura que cura o anterior. Se o Z80 lê a ROM pelo banco enquanto o 68000 faz DMA da SDRAM, os dois saem errados. No teste, o Z80 lia 4 KB da ROM sem parar, como um driver tocando sample, e o 68000 fazia DMAs de 1 KB:

| Caso | Somas erradas do Z80 | Words erradas na VRAM |
|---|---|---|
| Z80 sozinho | 0 de 30 | |
| DMA da RAM | 15 de 162 | 0 de 512 |
| DMA da ROM | 79 de 144 | 246 de 512 |
| DMA fill | 0 de 137 | 0 de 512 |
| DMA da ROM com o Z80 parado durante cada DMA | 0 de 40 | 0 de 512 |
| DMA da ROM, com o Z80 também escrevendo no YM | 104 de 118 | 381 de 512 |

O Z80 lê bytes errados (ruído no sample, driver de som perdido) e o DMA grava lixo na VRAM. Pedir o barramento do Z80 (`$A11100`) durante o DMA resolve, e é a correção do Neto para Mega Turrican, Phantasy Star III, Batman & Robin e Vectorman 1 e 2.

Zerar o bit 0 do `$B00010` deixa o DMA certo mesmo com o Z80 lendo, mas aí o Z80 passa a ler valores errados.

O 68000 fica parado durante o DMA, como no original: lendo o status logo depois do disparo, o DMA já aparece como terminado. Quanto tempo um DMA leva no RK2500 ainda não foi medido.
