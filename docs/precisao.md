# Precisão do 68000 e do Z80

## 68000

Medido em ciclos relativos ao `NOP` = 4, rodando da RAM, com `$B0001A = $0003`. Cada instrução foi repetida em dois blocos, de 8 e de 16 cópias, e a diferença de tempo entre eles dá o custo de 8 cópias.

| Instrução | Manual da Motorola | RK2500 |
|---|---|---|
| `NOP`, `MOVE.L D0,D2` | 4 | 4 |
| `MOVE.W (A0),D0` | 8 | 8 |
| `MOVE.L 4(A0),D0` | 16 | 16 |
| `MOVE.W D0,(A0)` | 8 | ~8 |
| `ADD.L D0,D2` | 8 | 4 |
| `LSL.L #8,D2` | 24 | ~12 |
| `MULU`, operando 0 e 16 bits | 38 e 70 | ~34 e ~54 |
| `MOVEM.L (A0),D0-D6` | 68 | ~58 |
| `BRA.W` | 10 | 8 |
| ler uma word da SDRAM | 16 | ~17 |
| `NOP` buscado da SDRAM | 4 | 4,5 |
| `MOVE.W` buscado da SDRAM | 8 | ~7,5 |

Os acessos à memória batem com o manual, mas operações longas entre registradores, deslocamentos, `MULU`, `MOVEM` e desvios saem mais rápido. Com o `NOP` valendo 4, uma linha do VDP deu 457 ciclos; a 9 MHz o esperado seria 572, então o `NOP` gasta uns 5 clocks do núcleo. Na prática, a velocidade do 68000 depende da mistura de instruções de cada jogo: o `$0503` dá 100% no laço medido, e um trecho cheio dessas instruções roda mais rápido que no original. Jogos com efeitos que dependem do tempo exato podem sair diferentes.

## Z80

Medido em T-states relativos ao `NOP` = 4, com `$B00012 = $0607` (3,54 MHz).

| Acesso | Manual | RK2500 |
|---|---|---|
| RAM do Z80 | 7 | 6,8 |
| YM2612 | 7 | 6,8 |
| PSG | 7 | 6,9 |
| `EX (SP),HL` | 19 | 18,9 |
| ROM pela janela do banco | ~10 no original | mais de 10 |
