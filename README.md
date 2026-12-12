# GhuLoader

<p align="center"><img src="assets/logo.png" alt="GhuLoader: um cartão SD no slot de um Mega Drive" width="704"></p>

Boot loader para o Mega Drive que a Tectoy lançou em 2017, o console que roda os jogos de um cartão SD. Ele substitui o menu de fábrica (`MDI.BIN`) e tenta deixar o console o mais perto possível de um Mega Drive original:

- clocks do 68000, Z80, PSG e FM medidos e acertados para 100% do original;
- save em qualquer jogo com SRAM e nos que salvam num EEPROM das placas Sega, EA e Acclaim de 16 Mbit, gravado no cartão na hora em que o jogo salva;
- Reset volta ao jogo, como num cartucho;
- correções gerais para os defeitos do chip (DMA vindo da ROM, DMA fill, Z80 durante o DMA, timers do YM2612), sem lista de jogos;
- capa ou tela de cada jogo, cheats de Game Genie e Action Replay, e opções por jogo (região, save e os clocks do 68000, do Z80 e do YM).

O console usa o SoC RedKid 2500. O que se descobriu sobre ele está em [docs/](docs/README.md).

## Telas

| Pasta ROM1 | Opções do jogo (botão C) |
|---|---|
| ![Lista de jogos da pasta ROM1, com a capa do Alex Kidd](assets/tela-rom1.png) | ![Opções do Flicky: região, save, cheats e as opções avançadas de clock](assets/tela-opcoes.png) |

| Cheats do Sonic 3 | Pastas do cartão |
|---|---|
| ![Lista de cheats de Action Replay do Sonic 3, com dois ligados](assets/tela-cheats.png) | ![Tela inicial com as pastas ROM1 a ROM6](assets/tela-pastas.png) |

## O que tem aqui

| Pasta | Conteúdo |
|---|---|
| `lancador/` | o boot loader, em C e assembly de 68000 |
| `comum/` | código de baixo nível: cartão SD, FAT, carga do jogo, saves, patches |
| `configurador/` | programa do PC que prepara o cartão |
| `docs/` | documentação do hardware e dos formatos |
| `assets/` | logo e telas |
| [`todo.md`](todo.md) | o que ainda falta fazer |

## Cartão SD

Antes de mexer no cartão, copie tudo dele para o PC e guarde: as ROMs, a pasta `TECTOY` (com o menu original da Tectoy) e, se você já usa o GhuLoader, o `TECTOY/SAVE/RKSAVES.BIN`, que tem todos os saves. Formatar apaga tudo, e o configurador não traz as ROMs de volta.

O cartão precisa estar em FAT32, como os que foram usados nos testes. Nos cartões de até 32 GB, o Windows formata em FAT32. Nos maiores, ele só oferece exFAT, que o GhuLoader não lê; para esses, use um programa que formate em FAT32.

Depois de formatar, abra o cartão no configurador. Ele cria as pastas `TECTOY/ROM/JOGOS` e `TECTOY/SYS` e o arquivo de saves, e o botão **Boot loader…** instala o GhuLoader.

Os jogos ficam em pastas dentro de `TECTOY/ROM`, e há dois jeitos de pôr eles lá. O botão **Adicionar jogos…** copia as ROMs e já gera a capa, os cheats e o patch de save de cada uma. Também dá para copiar as ROMs direto para a pasta do cartão, pelo Explorador de Arquivos, e depois clicar em **Preparar a pasta** no configurador, que gera a mesma coisa para os jogos que já estão lá. **Preparar todas as pastas** faz isso no cartão inteiro. Cada pedido entra no fim de uma fila, que aparece no rodapé com o botão **Parar**, e o configurador prepara vários jogos ao mesmo tempo; dá para continuar mexendo nele enquanto isso. Sem esse passo os jogos rodam, mas sem capa e sem cheats; os que gravam o save byte a byte não salvam, e alguns ficam sem as correções de DMA, que vêm no mesmo patch.

Na lista do configurador, os jogos que não rodam neste console aparecem em vermelho: o Virtua Racing, que precisa do chip SVP, jogos de 32X, de Pico ou de Master System e ROMs maiores que 7,5 MB. Em laranja ficam os que podem não rodar, porque o cartucho original tinha uma proteção ou um mapeador próprio que o console não imita. Ao escolher um jogo, o painel diz o motivo e também avisa quando ele roda com algum limite, como os que salvam num EEPROM que o GhuLoader ainda não imita ou os cartuchos J-Cart, que tinham duas portas de controle a mais. As listas de cartuchos especiais vêm do Genesis Plus GX.

## Instalar

Baixe o `GhuLoader.exe` do [release mais novo](https://github.com/ghurone/GhuLoader/releases/latest) e abra com o cartão no PC. O botão **Boot loader…** baixa o `MDI.BIN` do mesmo release e grava em `TECTOY/SYS`. O menu que estava lá (o da Tectoy ou o do Neto) vai para `TECTOY/ORIGINAL`, porque o firmware carrega qualquer arquivo `MDI*` que achar em `TECTOY/SYS`. Para voltar ao menu antigo, apague o `MDI.BIN` e mova o original de volta.

Sem o configurador, dá para baixar o `MDI.BIN` do release e copiar à mão, tirando o menu antigo de `TECTOY/SYS`.

O configurador acha o cartão sozinho, ou pergunta onde ele está. Com ele dá para adicionar e remover jogos, escolher a imagem de cada um (baixada do libretro, na versão que você quiser), mudar as opções do botão C, editar os cheats, gerar os patches de save e renomear jogos com o nome oficial. Ao abrir um cartão novo, ele cria o arquivo de saves (`TECTOY/SAVE/RKSAVES.BIN`), com lugar para 1024 jogos. O botão **Saves…** lista os saves do cartão. Dá para exportar cada save como `.srm`, o formato dos emuladores, e trazer para o cartão um save feito num emulador.

## Montar o boot loader

Precisa do [SGDK](https://github.com/Stephane-D/SGDK), só pelas ferramentas de 68000 (gcc, as, ld e objcopy), e de um shell com `make`, como o Git Bash no Windows. O SGDK traz um `make`.

    cd lancador
    make SGDK=C:/sgdk211

O resultado é `lancador/build/MDI.BIN`.

## Rodar o configurador pelo código

Precisa de Python 3 com Tkinter e dos pacotes de `configurador/requirements.txt`:

    pip install -r configurador/requirements.txt
    python configurador/GhuLoader.pyw

Para gerar o `GhuLoader.exe`, instale também o PyInstaller e rode `configurador\gerar_exe.bat`. O executável sai em `dist/`.

## Cuidado

O boot do console grava na flash interna qualquer arquivo `BOOT0*` ou `BOOT1*` que achar em `TECTOY/SYS`. É o atualizador da Tectoy, e um arquivo errado ali pode deixar o console sem firmware. O configurador avisa quando acha um arquivo assim. O boot loader nunca escreve na flash.

## Agradecimentos

Ao Esrael L. G. Neto, que documentou o RedKid 2500 no [guia do site dele](https://www.neto-games.com.br/hacking_guides/redkid2500.php) e fez o [Neto Boot Loader](https://www.neto-games.com.br/rom_hack/neto_boot_loader.php) e o [Neto MD-DOS](https://www.neto-games.com.br/neto_md_dos/neto_md_dos.php). O mapa dos registradores, os clocks e boa parte das correções por jogo vieram desse trabalho. O que o GhuLoader faz de outro jeito está em [docs/neto-e-tectoy.md](docs/neto-e-tectoy.md).

As capas e as telas vêm do [libretro-thumbnails](https://github.com/libretro-thumbnails/Sega_-_Mega_Drive_-_Genesis), e os cheats e os nomes dos jogos, do [libretro-database](https://github.com/libretro/libretro-database).
