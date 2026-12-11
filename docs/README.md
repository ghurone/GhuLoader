# O RK2500 por dentro

O Mega Drive que a Tectoy lançou em 2017 não usa os chips do Mega Drive original. Tudo fica dentro de um SoC, o RedKid 2500 (RK2500): 68000, Z80, VDP, YM2612 e PSG, mais um controlador de cartão SD e um bloco de registradores próprios em `$B00000`. Os jogos não rodam de cartucho: o menu lê a ROM do cartão SD e copia para uma SDRAM, que faz o papel da ROM.

Esta pasta reúne o que foi medido num console de verdade em dezembro de 2026, durante a escrita do lançador deste repositório. As informações vêm de programas de teste rodando no console, de cópias da flash, da SDRAM e dos registradores, e da leitura dos firmwares da Tectoy e do Neto Boot Loader.

| Arquivo | Assunto |
|---|---|
| [hardware.md](hardware.md) | peças, boot, mapa de memória, `JumpCtrl`, Reset |
| [registradores.md](registradores.md) | os registradores do SoC, um por um |
| [clocks-e-som.md](clocks-e-som.md) | clocks do 68000, Z80, PSG e FM; timers do YM2612 |
| [video-e-dma.md](video-e-dma.md) | saída de vídeo, DMA fill, DMA vindo da SDRAM, Z80 durante o DMA |
| [precisao.md](precisao.md) | ciclos do 68000 e do Z80 comparados aos do original |
| [cartao-sd.md](cartao-sd.md) | o controlador SD e as regras para gravar no cartão |
| [lancador.md](lancador.md) | como o lançador contorna cada defeito; formatos dos arquivos do cartão |
| [neto-e-tectoy.md](neto-e-tectoy.md) | o que o menu da Tectoy e o Neto Boot Loader fazem |

Os endereços são os do 68000, em hexadecimal com `$`. "Modo `$17`" e "modo `$04`" são valores do `SYS_MODE`, explicado em [hardware.md](hardware.md).

## Antes de testar no seu console

Desligar o console desfaz qualquer mudança de registrador, então sondar registradores é seguro, embora alguns bits travem o aparelho. Só a flash corre risco: o boot grava nela qualquer arquivo `BOOT0*` ou `BOOT1*` que encontrar em `TECTOY/SYS`, e um arquivo errado ali pode deixar o console sem firmware.
