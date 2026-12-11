# Para fazer

## Nota presa no PSG

Na Turma da Mônica na Terra dos Monstros (Brazil), às vezes, depois que um inimigo morre, a última nota de um efeito sonoro (parece a da moeda) fica tocando, aguda, até outro efeito usar o mesmo canal, por exemplo quando o personagem acerta alguém.

O clock do Z80 não é a causa: com 99%, o valor da Tectoy e do Neto, a nota continua presa. O defeito do Z80 lendo a ROM durante um DMA também não, porque o jogo quase não usa DMA. Ele copia os gráficos para o VDP com laços do 68000 (`move.l (a0)+,(a1)` na porta de dados), e o `analisar_dma.py` não acha nenhum disparo.

A suspeita é que o RK2500 perde a escrita do Z80 no PSG (`$7F11`, que passa pelo barramento do 68000) quando o 68000 está ocupado com o VDP. Se a escrita que zera o volume do canal some, a nota fica.

Próximos passos:

1. Jogar sem o `.PAT` (basta renomear o arquivo) e num emulador, para separar o que é do console, do jogo e do GhuLoader.
2. Se for o console, testar no hardware o Z80 escrevendo no PSG enquanto o 68000 escreve no VDP, como nos testes de DMA de [docs/video-e-dma.md](docs/video-e-dma.md), e ver se alguma escrita se perde.

## EEPROM das placas Acclaim de 32 Mbit

NBA Jam Tournament Edition, NFL Quarterback Club, NFL Quarterback Club 96, College Slam, Frank Thomas Big Hurt Baseball e Blockbuster World Video Game Championship II usam uma placa de EEPROM que o GhuLoader ainda não imita. Eles rodam, mas sem save, e o configurador avisa.

Pela lista do Genesis Plus GX, a placa funciona assim:

- uma escrita de byte em endereço ímpar de `$200000-$2FFFFF` leva o bit 0 ao SDA;
- uma escrita de byte em endereço par leva o bit 0 ao SCL;
- uma escrita de word troca o banco: com o bit 0 em 1, a ROM aparece em `$200000-$2FFFFF`; com 0, a leitura dessa faixa devolve o SDA do chip no bit 0.

Falta uma placa `acclaim32` no `configurador/eeprom.py` e, no `comum/linha_a.s`, a troca de banco, parecida com a do `$A130F1` nos jogos grandes com SRAM. Enquanto o EEPROM estiver mapeado, a faixa inteira precisa devolver o bit do chip, e a ROM precisa voltar quando o jogo trocar de novo.

## EEPROM da Codemasters

Vem depois da Acclaim. São Micro Machines 2, Micro Machines Military, Micro Machines 96, Brian Lara Cricket e Brian Lara Cricket 96 / Shane Warne Cricket. O jogo escreve nos pinos em `$300000-$37FFFF` (SCL no bit 1, SDA no bit 0) e lê o SDA em `$380000-$3FFFFF`, no bit 7; os outros bits dessa leitura são os controles do J-Cart.

## Testes no console que faltam

- Salvar de novo num jogo de SRAM, como Sonic 3 ou Shining in the Darkness, com a correção do Reset da 1.1.
- EEPROM da placa EA: NHLPA Hockey 93 ou Rings of Power.
- EEPROM da placa Acclaim de 16 Mbit: NBA Jam.
