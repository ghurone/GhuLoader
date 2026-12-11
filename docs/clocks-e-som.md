# Clocks e som

## Clocks

O 68000 e o Z80 seguem a mesma fórmula, medida contra o VBlank:

    clock = 27 MHz ÷ (byte baixo + byte alto ÷ 10)

| Registrador | Valor | Clock | Em relação ao original |
|---|---|---|---|
| `$B0001A` 68000 | `$0003` | 8,99 MHz | 117,2% (o padrão do Neto) |
| | `$0303` | 8,18 MHz | 106,6% |
| | `$0503` | 7,67 MHz | 100,1% (o que o firmware deixa) |
| | `$0803` | 7,07 MHz | 92,2% (a Tectoy, para jogos fora da lista dela) |
| `$B00012` Z80 | `$0607` | 3,54 MHz | 99,0% (Tectoy e Neto) |
| | `$0507` | 3,59 MHz | 100,3% |

Os valores fiéis ao Mega Drive NTSC são `$0503` para o 68000 e `$0507` para o Z80. O 68000 foi medido rodando da SDRAM; da RAM ele faz 7,91 MHz com o mesmo valor, porque a SDRAM tem uma pequena espera. Esses números valem para o laço medido: o núcleo não gasta os mesmos ciclos do 68000 original em todas as instruções ([precisao.md](precisao.md)).

## PSG

O `$B00018` parece dividir uns 432 MHz (hipótese que bate com as medições): o boot deixa `$00B4`, e o Lá de 440 Hz sai em uns 293 Hz, perto dos 295 Hz previstos.

| Valor | Clock do PSG | Afinação medida |
|---|---|---|
| `$0077` (Tectoy e Neto) | ≈ 3,63 MHz | +19,4 cents |
| `$0078` | ≈ 3,60 MHz | +4,6 cents |
| `$0079` | ≈ 3,57 MHz | −9,4 cents |

O original usa 3,58 MHz, entre `$78` e `$79`, e o `$0078` fica mais perto do Lá.

## FM (`$B01054`)

O registrador tem duas metades independentes. O byte alto divide o clock do YM2612 e define o tom. Cada passo muda uns 46 cents, e `$26` é o mais perto do Lá 440: medido com afinador, sai 9,7 cents acima, sem ajuste mais fino possível. Com `$30` (valor que o Sik usa no Tanglewood), um Lá vira Fá.

O byte baixo não muda o tom. Ele é o clock dos timers A e B do YM2612:

- tique = 1,678 MHz ÷ (byte baixo & `$3F`). Com `$20`, 52,47 kHz; o Mega Drive NTSC tem 53,27 kHz. Com os 6 bits baixos em zero, o timer dispara sem parar.
- Os timers contam um tique a mais por volta. O timer A estoura a cada 1024 − N + 1 tiques, e o B a cada 16 × (256 − N + 1). Só esse modelo fecha com os 18 números medidos, com erro máximo de 0,5%.
- O flag de ocupado (bit 7 do status) nunca liga.

O tique a mais pesa nos períodos curtos. Com `$2620`, um driver que toca sample com o timer A a cada 4 tiques fica 21% lento, e uma música no timer B com N = 200 fica 3,2% lenta. Com `$261F`, essa música fica a −0,1%. As listas de jogos do Neto e da Tectoy, com valores como `$261A`, `$261B`, `$2616` e `$261E`, corrigem de ouvido esse efeito em jogos que tocam voz pelo timer (Show do Milhão, Earthworm Jim, Comix Zone, Alien Storm, Side Pocket, OutRun).

O YM2612 aceita escritas do 68000 (`$A04000`, com o barramento do Z80) e do Z80 (`$4000`), com o mesmo som.

## Timbre

Comparando gravações (ruído branco e tons), nenhum registrador candidato mudou o timbre: `$B01068` (`$0164`, o valor do Neto, e `$FFFF`), `$B0105C`, `$B0105E`, `$B01082`, `$B00014` e `$B0001C` ficaram iguais dentro de ±1 dB. O `$B0105C = $FFFF` deu +3 dB nos agudos, no limite do ruído da medida, e precisa ser repetido. O filtro de saída do Mega Drive original não tem equivalente conhecido no RK2500.

## Z80

O Z80 roda a 3,54 MHz com `$0607`. Os acessos à RAM do Z80, ao YM e ao PSG gastam o mesmo que no original. A leitura da ROM pela janela do banco (`$8000-$FFFF`) passa de 10 T-states, um pouco mais que no original, então drivers que tocam sample lendo a ROM num laço contado andam um pouco mais devagar ([precisao.md](precisao.md)).
