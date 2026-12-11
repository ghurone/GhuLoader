# Registradores do RK2500

A coluna "Lido" é o valor lido num console rodando o menu, no modo `$17`. Uma varredura leu `$A10000-$A1FFFF`, `$B00000-$B0FFFF` e `$500000-$50FFFF` inteiros, nos modos `$17` e `$04`, sem nenhuma leitura travar. Fora dos registradores listados aqui, tudo lê zero.

"Tectoy", "Neto" e "MD-DOS" indicam quais firmwares escrevem no registrador. Um registrador que nenhum firmware escreve e que tem valor diferente de zero provavelmente é atualizado pelo próprio hardware.

## E/S: `$A1xxxx`

| Endereço | Lido | O que se sabe |
|---|---|---|
| `$A10006` | `$FBFF` | dados da porta 3, acesso word. O boot mexe no bit 10 (pino extra) |
| `$A1000C` | `$0400` | controle da porta 3, acesso word. A Tectoy faz `&= $FBFF` antes de um jogo |
| `$A10010` | `$00FF` | `$00FF` no modo `$17`, `$0000` no `$04` |
| `$A10104` | | pinos extras. O bit 0 muda com o modo (`$9FDF`/`$9FDE`). Antes do jogo a Tectoy faz `\|= $0884` |
| `$A10106`, `$A10108` | | pinos extras (Tectoy, Neto) |
| `$A1010A` | | pinos extras. O boot liga o bit 11 |
| `$A1010C` | | pinos extras. Antes do jogo `&= $F77B`; no caminho do cartucho a Tectoy faz `\|= $444` |
| `$A1010E` | | modo do controle: `$00C0` controle da TV, `$00CE` sem X, Y e Z (portátil), `$00DE` todos os botões |
| `$A10112`, `$A10114` | `$0FFF` | nenhum firmware usa |
| `$A10116` | `$3F7F` | nenhum firmware usa |
| `$A1011E` | `$205F` | nenhum firmware usa |
| `$A11100` | `$81FF` | barramento do Z80, como no original. Repete a cada 4 bytes até `$A111FF` |
| `$A11200` | `$0000` | reset do Z80, como no original. Segurar o Z80 em reset também segura o YM2612 |
| `$A11310` | | trava do `JumpCtrl`: `$8001` antes de escrever nele, `$8000` depois |
| `$A130F1` | | liga a SRAM no original. Aqui não libera a escrita de byte |
| `$A130F3-$A130FF` | | mapeador da Sega, janelas de 512 KB |

`$A13000` e `$A14000` leem zero.

## Sistema e clocks: `$B000xx`

Este bloco só lê o valor real no modo `$17`. No `$04` tudo lê zero.

| Endereço | Lido | O que se sabe |
|---|---|---|
| `$B00000` | `$0000` | escrito pela Tectoy no boot; função desconhecida |
| `$B00002` | `$FFFF` | só o hardware escreve |
| `$B00004` | `$03FF` | só o hardware escreve |
| `$B00010` | `$03FF` | o boot mexe nos bits 3, 6 e 8. O bit 0 parece decidir quem tem prioridade na SDRAM entre o Z80 e o DMA ([video-e-dma.md](video-e-dma.md)). Os bits `$0002`, `$0020` e `$0100` travam o console |
| `$B00012` | `$0607` | clock do Z80 ([clocks-e-som.md](clocks-e-som.md)) |
| `$B00014` | `$015F` | a Tectoy e o Neto escrevem `$015F`; função desconhecida |
| `$B00016` | `$0070` | desconhecido |
| `$B00018` | `$00B4` | clock do PSG |
| `$B0001A` | `$0003` | clock do 68000 |
| `$B0001C` | `$0002` | a Tectoy escreve; função desconhecida |
| `$B0001E` | `$0002` | desconhecido |
| `$B00030-$B00034` | `$0010`, `$0005`, `$2000` | parece um PLL: 27 MHz × `$10` = 432 MHz, a base do clock do PSG. O `$B00034` varia (`$2000`, `$220A`). Hipótese |
| `$B00038-$B0003C` | `$0010`, `$0005`, `$2000` | outro igual, também variando no `$B0003C` |
| `$B00040-$B00048` | `$0004`, `$019D`, `$0050`, `$0003` | só o hardware escreve |
| `$B00200-$B003FF` | | controlador do cartão SD ([cartao-sd.md](cartao-sd.md)) |
| `$B00400-$B005FF` | | bloco desconhecido: 16 valores, cada um repetido duas vezes, que se repetem a cada 64 bytes (`FC00 4062 FFFF FF17 FFFF FF80 0000 0000 F000 FF55 FFFF FF00 FFFF…`). Nenhum firmware usa |

## Vídeo, mapa e som: `$B010xx`

| Endereço | Lido | O que se sabe |
|---|---|---|
| `$B01000` | `$0425` | formato da saída: `$03A0` LCD (portátil), `$0425` PAL-M, `$0420` NTSC (Tectoy), `$04A0` NTSC (Neto), `$04A6` PAL |
| `$B01002`, `$B01004` | `$0002`, `$0000` | a Tectoy escreve; função desconhecida |
| `$B01006` | `$0000` | ajuste da subportadora: `$0000` NTSC e PAL-M, `$0020` PAL |
| `$B01008` | `$FF07` | `$FF07` no boot, `$FF0D` em PAL 50 Hz. A Tectoy e o Neto fazem `\|= $10` antes de um jogo |
| `$B0100A` | `$0009` | `JumpCtrl` ([hardware.md](hardware.md)) |
| `$B0100C` | `$0C0A` | região: bit 2 em 1 é PAL (Américas e Ásia `$0C0A`, Europa `$0C0E`) |
| `$B0100E` | `$07FF` | só o hardware escreve |
| `$B01014` | `$0033` | vídeo; a Tectoy ajusta por modo |
| `$B01016` | `$0000` | posição da imagem: byte alto Y em pixels, byte baixo X em unidades de 8 pixels |
| `$B01018` | `$001C` | deslocamento vertical: `$15` portátil, `$1C` NTSC e PAL-M, `$35` PAL |
| `$B0101A` | `$0122` | vídeo: `$0122` NTSC e PAL-M, `$012C` PAL |
| `$B0101C` | `$00FF` | só o hardware escreve |
| `$B0101E` | `$0003` | bit 0: em 1 (o boot liga) o DMA fill do VDP quase não grava. Bit 2: Japão |
| `$B01020` | `$00E0` | nenhum firmware usa |
| `$B01022`, `$B01026` | `$0000` | vídeo, desconhecidos |
| `$B01024` | `$0433` | só o hardware escreve |
| `$B01028` | `$0000` | `68K_END`, word baixa |
| `$B0102A` | `$0002` | `68K_END`, word alta |
| `$B0102E` | `$0001` | nenhum firmware usa |
| `$B01030` | `$2002` | mapa. O Neto escreve `$A130` |
| `$B01032` | `$3F00` | mapa. O Neto escreve `$3FFC` |
| `$B01036` | `$0000` | modo de mapeamento. A Tectoy usa 1 no boot, 5, 7 e os bits `$15` no caminho do cartucho. Dois bits mudam o que aparece em `$200000` |
| `$B01038` | `$4517` | largura da imagem, byte baixo em unidades de 8 pixels |
| `$B0103C` | `$0003` | `SDRAM_END`, word alta em unidades de 64 KB |
| `$B0103E` | `$FB00` | `SDRAM_END`, word baixa |
| `$B01046` | `$0001` | nenhum firmware usa |
| `$B01054` | `$2620` | FM: o byte alto divide o clock do som, o baixo é o clock dos timers ([clocks-e-som.md](clocks-e-som.md)) |
| `$B0105C` | `$0551` | a Tectoy zera; não muda o som |
| `$B0105E` | `$0000` | a Tectoy zera no boot e antes de um jogo; não muda o som |
| `$B01066` | `$0FFF` | nenhum firmware usa |
| `$B01068` | `$0000` | o Neto escreve `$0164` antes de entregar o console ao jogo; não muda o som |
| `$B01080` | `$0000` | lido no boot pela Tectoy e pelo Neto. Talvez identifique o modelo |
| `$B01082` | `$0000` | não muda o som |

## Controlador da flash e da SDRAM: `$5000xx`

Só 8 bits de endereço são decodificados: `$500000-$5000FF` se repete a cada 256 bytes até `$50FFFF`.

| Endereço | Lido | O que se sabe |
|---|---|---|
| `$500000` | `$0F68` | o MD-DOS lê |
| `$500004` | `$9451` | "SDRAM CTR" no firmware. A Tectoy escreve 2 ao configurar a SDRAM |
| `$500006` | `$00A3` | a Tectoy escreve 0 na mesma rotina |
| `$50000C` | `$2008` | configuração da SDRAM: a Tectoy escreve `$0200`, espera o bit 9 apagar, escreve `$2009` e espera o bit 0 apagar |
| `$5000E0` | `$0000` | `FLASH_MODE`: `$0005` para acessar a flash, `$0105` no uso normal. Sempre lê 0 |
| `$5000F0-$5000FE` | | só o hardware escreve |

Este bloco não foi sondado: mexer no controlador da SDRAM com o programa rodando nela é arriscado demais às cegas.
