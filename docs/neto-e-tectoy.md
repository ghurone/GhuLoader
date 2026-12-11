# O menu da Tectoy e o Neto Boot Loader

Antes deste lançador, havia dois `MDI.BIN` para o console: o menu de fábrica da Tectoy e o Neto Boot Loader, de Esrael L. G. Neto (versão 1.46a, de 2018), seguido pelo Neto MD-DOS (até a 1.12, de 2026). Esta página resume o que cada um faz com o hardware, lido nos binários.

## Menu da Tectoy

"TECTOY MEGA DRIVE REV19 / MDI 2.05", de novembro de 2017, com 384 KB, escrito em C.

- Lê o jogo do cartão um setor por vez e copia para a SDRAM pela janela em `$400000`, com o 68000 no clock 2 durante a cópia.
- Ajusta os clocks pelo código do cartucho (`$180`). Começa com 68000 `$0003`, Z80 `$0607` e PSG `$0077`. Os jogos da lista dele têm valores próprios de clock e FM; para os outros, usa 68000 `$0803` (92% da velocidade original) e não mexe no FM.
- Não tem save para jogos do cartão. Os textos "GRAVANDO" e "APAGANDO" do firmware são do atualizador da flash.
- O vídeo fica sempre em PAL-M: o modo está fixo no código.
- Antes do jogo, desliga os controles, pede o barramento e segura o Z80 em reset, silencia o PSG e copia a rotina de salto para `$FF70C4`. A limpeza da RAM antes do jogo pula essa área.
- O Z80 do menu é um tocador de sample que lê o som da ROM pelo banco. Quando o menu toca um som, isso cura o DMA vindo da SDRAM, sem querer ([video-e-dma.md](video-e-dma.md)).
- A rotina que grava a flash (`Flash_GravarWords`) só é usada pelo atualizador.

## Neto Boot Loader e MD-DOS

- Tem uma tabela de jogos (cerca de 100 no Boot Loader, 114 no MD-DOS) com código do cartucho, perfil de clock e patches. Os patches são pares de endereço e código substituto (por exemplo, `jsr $300000; nop`). Para o save, o código do Neto troca a escrita de byte em `$200000` por escrita de word em `$400000 | (endereço & $FFFFE)`.
- Clocks padrão: 68000 `$0003` (117% da velocidade original), Z80 `$0607`, PSG `$0077` e FM `$2620`.
- Antes do jogo, escreve `$B01068 = $0164`, liga o bit 4 do `$B01008` e zera o bit 0 do `$B0101E`.
- Ao abrir o menu, carrega no Z80 um programa de 206 bytes que põe o banco em 0, copia os bytes `$000000-$000013` da ROM para `$1000` da RAM do Z80 e fica em laço. O 68000 nunca lê esse resultado, então a única função do programa é o Z80 ler a ROM pelo banco, o que cura o DMA da SDRAM. O MD-DOS 1.12 tem o mesmo programa.
- Antes do jogo, apaga a RAM do Z80 inteira, o que não desfaz a cura.
- O `FReset` do MD-DOS só pula os testes do próprio MD-DOS (marca `"FRES"`), não os do firmware.
- O MD-DOS 1.12 tem o checksum do cabeçalho zerado e roda normalmente: o firmware não confere o checksum do `MDI.BIN`.

## As correções do Neto e este lançador

| Correção do Neto | Jogos | Neste lançador |
|---|---|---|
| Escrita de byte no save vira word | uns 30 | geral: o analisador acha as escritas de byte em qualquer ROM com SRAM |
| `nop` ou `bra` no teste de checksum | Beyond Oasis, Ys III, King Colossus e outros | o lançador acerta o checksum do cabeçalho depois de aplicar o `.PAT` |
| Clock de 92% | Castlevania, Lion King, Mickey Mania, Virtua Fighter 2, Vectorman 1 e 2, Mega Turrican, Truxton | não precisa: o Neto deixa todos a 117%, e o lançador usa 100% |
| Byte baixo do FM por jogo | 17 jogos com voz | é o clock dos timers do YM ([clocks-e-som.md](clocks-e-som.md)). Padrão `$261F` e a lista do Neto para esses jogos |
| Z80 parado durante o DMA | Mega Turrican, Phantasy Star III, Batman & Robin, Vectorman 1 e 2 | geral: o analisador acha os disparos de DMA em que o Z80 do jogo pode estar lendo a ROM (13 das 39 ROMs do cartão da Tectoy) |
| `nop` em outros pontos | FIFA 95, 96 e 97, Zool, Nigel Mansell, Super Monaco GP II, Legend of Galahad | não estudado |
| `$B01068 = $0164` e `$B01008 \|= $10` antes do jogo | todos | o lançador faz o `$B01008`, como a Tectoy. O `$B01068` não mudou o som |
| Bit 0 do `$B0101E` zerado | todos | igual |
| Z80 lê a ROM pelo banco ao abrir o menu | todos | o lançador faz a leitura no salto para o jogo |
