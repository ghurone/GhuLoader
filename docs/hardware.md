# Hardware, boot e memória

## Peças

- SoC RedKid 2500 com 68000, Z80, VDP, YM2612 e PSG.
- Flash MX29LV160 de 2 MB (TSOP48) com o firmware de boot e dois jogos.
- SDRAM de 8 MB (EM638165). Guarda o menu e a ROM do jogo.
- Controlador de cartão SD em hardware, em `$B00200-$B00300` ([cartao-sd.md](cartao-sd.md)).
- Pinos extras de E/S nos bytes altos dos registradores do controle (`$A10006`, `$A1000C`) e em `$A10104-$A10110`. A flash e o SD dividem parte deles.

## O boot

O boot fica no começo da flash. Ele se identifica como "TECTOY MEGA DRIVE REV19 - BOOT", versão 1.04, compilado em 10/04/2017, e é o mesmo código C do menu da Tectoy: das 308 funções, 303 são iguais às do `MDI.BIN` dela.

1. Rodando da flash, a partir de `$200`, o boot desliga as interrupções, mexe nos pinos extras, destrava o `SYS_MODE` (escreve `$55`, `$AA` e `$0E` em `$0`) e faz a inicialização padrão da Sega, que zera a RAM do 68000, a VRAM, a CRAM e a VSRAM. Depois zera a RAM de novo e copia os dados iniciais para `$FF0000`, entre eles o driver do SD.
2. Como o bit 3 do `JumpCtrl` ainda está desligado, ele sabe que está na flash: configura a SDRAM, copia a si mesmo para ela em blocos de 8 KB e salta para a cópia.
3. Rodando da SDRAM (bit 3 ligado), grava `SYS_MODE = $1F`, liga o bit 3 do `$B00010`, grava `$B00014 = $15F`, liga o bit 11 do `$A1010A` e mostra a tela "PRODUCED BY OR UNDER LICENSE FROM SEGA" por uns 60 quadros. Nessa tela, segurar A mostra "BOOT 1.04", e Baixo + A + B abre um teste de controles de fábrica.
4. Procura em `TECTOY/SYS`, nesta ordem:
   - `BOOT0*`: grava o arquivo na flash e trava;
   - `BOOT1*`: o mesmo, em outra posição da flash;
   - `MDI*`: carrega o menu na SDRAM em `$020000` e salta para ele.

   Sem nenhum desses, mostra "ERRO NO ARQUIVO DE SISTEMA / VERIFIQUE SD CARD".

O `BOOT0`/`BOOT1` é o atualizador oficial da Tectoy, e é o único jeito conhecido de estragar o console pelo cartão.

O texto de depuração do boot e do menu (`Printf`) sai pela serial do controle 1 (`$A1000F`). Como o `$A10013` fica em 0, a serial está desligada e nada sai. O firmware também tem um visualizador de memória pela mesma serial ("Press any key to view data at 0x%x").

## A flash

| Endereço | Conteúdo |
|---|---|
| `$000000-$012CA1` | boot (código e dados) |
| `$012CA2-$018FFF` | zeros |
| `$019000-$098FFF` | Super Hang-On (World) (Rev A), ROM original |
| `$099000-$0B8FFF` | Fatal Labyrinth (USA, Europe), ROM original |
| `$0B9000-$1FFFFF` | vazio (`$FF`) |

Para ler a flash: `FLASH_MODE` (`$5000E0`) = 5, `$A11310 = $8001`, `JumpCtrl = $14` e os pinos extras como na rotina de gravação da Tectoy. A flash aparece em `$000000-$1FFFFF`. Na saída, grave `FLASH_MODE = $105` fixo: o registrador sempre lê 0, e voltar o valor lido trava o console.

## SYS_MODE

O `SYS_MODE` fica no endereço `$000000` (escrita de word):

| Valor | Uso |
|---|---|
| `$04` | normal, em que os jogos rodam |
| `$17` | programação, em que o menu roda |
| `$1F` | usado pelo boot |

Vários blocos só existem no modo `$17`: os clocks em `$B00002-$B00048` e o controlador do SD (`$B00200-$B005FF`) leem zero no modo `$04`. Por isso um save no meio do jogo precisa passar para o modo `$17` antes de mexer no cartão.

## JumpCtrl e o mapa da SDRAM

O `JumpCtrl` (`$B0100A`) decide o que aparece no espaço do 68000. Toda escrita nele vem entre `$A11310 = $8001` e `$A11310 = $8000`.

| Valor ou bit | Efeito |
|---|---|
| `1` | jogo da flash em `$000000`, a partir do `68K_END` (os jogos internos) |
| `9` | SDRAM em `$000000`, a partir do `68K_END` (o menu e os jogos do cartão) |
| bit 3 | rodando da SDRAM (é assim que o boot sabe em que etapa está) |
| `$10` | janela de 1 MB da SDRAM em `$400000-$4FFFFF`, a partir do `SDRAM_END` |
| `$14` | flash inteira em `$000000-$1FFFFF`, para leitura e gravação |
| bit 5 (`$20`) | modo SD, ligado só durante cada operação no cartão |

- `68K_END` (`$B0102A` alto, `$B01028` baixo) é o endereço da SDRAM que aparece em `$000000`. O firmware carrega o menu em `$020000`, então é esse o valor quando o menu começa.
- `SDRAM_END` (`$B0103C` alto, em unidades de 64 KB, e `$B0103E` baixo) é o começo da janela em `$400000`. Para passar de 1 MB, soma-se `$10` ao alto e volta-se a escrever a partir de `$400000`.
- Com a janela aberta, a ROM do menu some, também para leitura. Código que roda da SDRAM não pode trocar o `JumpCtrl`: ele perde o chão e a tela fica preta. Esse código tem que rodar da RAM.
- Com o 68000 no clock 2 (`$B0001A = 2`, que a Tectoy usa durante o SD e a janela), código rodando da SDRAM quebra com address error. A mesma regra vale: o que roda nesse trecho fica na RAM.

Com um jogo rodando (`JumpCtrl = 9`), o espaço de `$000000` até pelo menos `$4FFFFF` é a SDRAM em sequência a partir do `68K_END`.

## Escrita de byte

A SDRAM ignora escrita de byte em todo esse espaço, mesmo com `$A130F1 = 1`. Escrita de word funciona em qualquer lugar, inclusive na área da ROM. Como quase todo jogo grava o save byte a byte em `$200001`, `$200003` e assim por diante, o save padrão não funciona. A sonda que trocou um bit por vez em `JumpCtrl`, `$B01036`, `$B00010`, `$B0100C` e nos registradores desconhecidos não achou nenhum que libere a escrita de byte. Os bits `$0002`, `$0020` e `$0100` do `$B00010` travam o console; o `$0020` deixa metade da tela preta e a outra cinza.

## Mapeador

O RK2500 implementa o mapeador da Sega em `$A130F3-$A130FF`, com janelas de 512 KB (guia do Neto). O Super Street Fighter II, de 5 MB, roda.

## Reset

O botão Reset reinicia o firmware inteiro, que mostra a tela da Sega e recarrega o `MDI.BIN`. O caminho é o mesmo do boot, e não há nenhum teste antes de apagar a memória.

- A SDRAM sobrevive: o jogo carregado e o que ele escreveu continuam lá.
- A RAM do 68000, a VRAM, a CRAM, a VSRAM e a RAM do Z80 são apagadas e sobrescritas. Um Reset de cartucho de verdade, que preserva a RAM (o X-Men depende disso), não é possível sem mudar a flash.
