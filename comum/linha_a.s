| linha_a.s - escrita de byte na SRAM dos jogos (e as de word, os disparos
| de DMA e os pinos do EEPROM que o .PAT pede)
|
| A SRAM do jogo e a propria SDRAM, que ignora escrita de byte. No PC,
| configurador/analisar_sram.py acha cada escrita de byte que pode cair na SRAM e
| guarda a instrucao ja decodificada numa tabela; na carga ela vira $Axxx
| (xxx = indice na tabela). O 68000 desvia pelo vetor 10 e esta rotina faz
| a instrucao: calcula os enderecos, faz a operacao num registrador com as
| flags do programa (quem calcula as flags e o proprio 68000) e grava. Na
| faixa da SRAM a gravacao vira leitura+escrita de word; fora dela e um
| byte normal, entao uma instrucao que tambem escreve na RAM continua certa.
|
| Descritor (16 bytes, gerado por configurador/descritor.py):
|   0 operacao  1 tamanho da instrucao original em bytes
|   2 modo e registrador da fonte (8 = valor no registrador, 9 = sem fonte)
|   4 modo e registrador do destino
|   6 as words de extensao da instrucao original, na ordem
| Quadro na pilha propria: d0-d7 em 0-28, a0-a6 em 32-56, SR em 60, PC em 62.
|
| A rotina roda numa pilha propria, fora da memoria do jogo: as tarefas do
| Comix Zone tem pilhas de uns 100 bytes, e o quadro com os registradores
| estourava a pilha delas. Na pilha do jogo fica so o SR e o PC que o 68000
| empilha. A SDRAM ignora escrita de byte, entao o quadro so recebe word e long.

	.ifndef	LINHA_A_TABELA
	.equ	LINHA_A_TABELA, 0x4F2000
	.endif
	.ifndef	LA_PILHA
	.equ	LA_PILHA, 0x4F7000
	.endif
	.equ	LA_SP, LA_PILHA			| long: a pilha do jogo, com SR e PC da excecao
	.ifndef	SRAM_INI
	.equ	SRAM_INI, 0x200000
	.equ	SRAM_FIM, 0x400000
	.endif

	.equ	E_OP, 0
	.equ	E_TAM, 1
	.equ	E_SMODO, 2
	.equ	E_SREG, 3
	.equ	E_DMODO, 4
	.equ	E_DREG, 5
	.equ	E_EXT, 6

	.equ	OP_SCC, 13
	.equ	OP_MOVEP_W, 14
	.equ	OP_MOVEP_L, 15
	.equ	OP_BANCO, 16			| escrita em $A130F1 (jogo de mais de 2 MB)
	.equ	OP_DMA_W, 17			| disparo de DMA (analisar_dma.py)
	.equ	OP_DMA_L, 18
	.equ	OP_SRAM_W, 19			| move/clr de word ou long na SRAM
	.equ	OP_SRAM_L, 20

| EEPROM serial (I2C): estado em EE_EST (EepromEstado de patches.h) e a
| memoria do chip em EE_DADOS, no espaco do jogo
	.ifndef	EE_EST
	.equ	EE_EST, 0x4F1800
	.equ	EE_DADOS, 0x4F4000
	.endif
	.equ	EE_ATIVO, 0
	.equ	EE_SCL_BIT, 2
	.equ	EE_SDA_BIT, 4
	.equ	EE_OUT_BIT, 6
	.equ	EE_SO_IMPAR, 8			| 1: byte em endereco par nao chega ao chip
	.equ	EE_ADR_BITS, 10			| 7 (X24C01), 8 ou 16
	.equ	EE_MASCARA, 12			| tamanho da memoria - 1
	.equ	EE_PAGINA, 14			| tamanho da pagina de escrita - 1
	.equ	EE_SDA, 16
	.equ	EE_SCL, 18
	.equ	EE_SDA_ANT, 20
	.equ	EE_SCL_ANT, 22
	.equ	EE_CICLOS, 24			| bit do byte em curso, 1-8, e 9 no ACK
	.equ	EE_RW, 26
	.equ	EE_DEV, 28			| long: bits altos do endereco
	.equ	EE_PALAVRA, 32
	.equ	EE_BUFFER, 34
	.equ	EE_ESTADO, 36
	.equ	EE_LEITURA, 38			| long: outro endereco que o jogo le (0 = nenhum)
	.equ	EE_ESCRITAS, 42			| contadores, para depurar
	.equ	EE_GRAVADOS, 44
	.equ	ES_ESPERA, 0
	.equ	ES_PARADO, 1			| espera o STOP
	.equ	ES_DISPOSITIVO, 2
	.equ	ES_PALAVRA7, 3			| X24C01: 7 bits de endereco e o R/W
	.equ	ES_ALTO, 4
	.equ	ES_BAIXO, 5
	.equ	ES_GRAVAR, 6
	.equ	ES_LER, 7

	.text
	.globl	linha_a_ini
	.globl	linha_a_fim
	.even
linha_a_ini:
	ori.w	#0x0700, sr			| a pilha propria nao aguenta um gancho dentro de outro
	move.l	sp, (LA_SP).l
	lea	(LA_PILHA - 6).l, sp		| lugar do SR e do PC, copiados da pilha do jogo
	movem.l	d0-d7/a0-a6, -(sp)
	movea.l	sp, a6
	movea.l	(LA_SP).l, a5
	move.w	(a5)+, 60(a6)
	move.l	(a5), 62(a6)
	movea.l	62(a6), a5			| a5 = o $Axxx
	move.w	(a5), d0
	andi.l	#0x0fff, d0
	lsl.l	#4, d0
	lea	(LINHA_A_TABELA).l, a4
	adda.l	d0, a4				| a4 = descritor
	lea	E_EXT(a4), a3			| a3 = proxima word de extensao
	moveq	#0, d7
	move.b	E_OP(a4), d7
	cmpi.b	#OP_BANCO, d7
	beq	la_banco
	cmpi.b	#OP_DMA_W, d7
	bcc	la_dma
	cmpi.b	#OP_MOVEP_W, d7
	bcc	la_movep

	bsr	la_fonte			| d0 = byte da fonte
	move.b	E_DMODO(a4), d4
	move.b	E_DREG(a4), d5
	bsr	la_endereco			| a0 = destino
	move.b	(a0), d1			| ler byte funciona na SDRAM
	| trecho da operacao: op * 6; o Scc escolhe pela condicao
	lea	la_ops(pc), a2
	move.w	d7, d6
	cmpi.b	#OP_SCC, d7
	bne.s	1f
	lea	la_scc(pc), a2
	moveq	#0, d6
	move.b	E_SREG(a4), d6
1:	move.w	d6, d2
	add.w	d6, d6
	add.w	d2, d6
	add.w	d6, d6
	cmpi.b	#10, d7			| bset/bclr/bchg em byte: bit 0-7
	bcs.s	2f
	cmpi.b	#OP_SCC, d7
	bcc.s	2f
	andi.b	#7, d0
2:	move.w	60(a6), ccr			| flags do programa (X entra em negx)
	jmp	0(a2, d6.w)

la_ops:
	move.b	d0, d1				| 0 move
	bra.w	la_gravar
	clr.b	d1				| 1 clr
	bra.w	la_gravar
	or.b	d0, d1				| 2 or
	bra.w	la_gravar
	and.b	d0, d1				| 3 and
	bra.w	la_gravar
	eor.b	d0, d1				| 4 eor
	bra.w	la_gravar
	add.b	d0, d1				| 5 add
	bra.w	la_gravar
	sub.b	d0, d1				| 6 sub
	bra.w	la_gravar
	not.b	d1				| 7 not
	bra.w	la_gravar
	neg.b	d1				| 8 neg
	bra.w	la_gravar
	negx.b	d1				| 9 negx
	bra.w	la_gravar
	bset	d0, d1				| 10 bset
	bra.w	la_gravar
	bclr	d0, d1				| 11 bclr
	bra.w	la_gravar
	bchg	d0, d1				| 12 bchg
	bra.w	la_gravar
la_scc:
	st	d1
	bra.w	la_gravar
	sf	d1
	bra.w	la_gravar
	shi	d1
	bra.w	la_gravar
	sls	d1
	bra.w	la_gravar
	scc	d1
	bra.w	la_gravar
	scs	d1
	bra.w	la_gravar
	sne	d1
	bra.w	la_gravar
	seq	d1
	bra.w	la_gravar
	svc	d1
	bra.w	la_gravar
	svs	d1
	bra.w	la_gravar
	spl	d1
	bra.w	la_gravar
	smi	d1
	bra.w	la_gravar
	sge	d1
	bra.w	la_gravar
	slt	d1
	bra.w	la_gravar
	sgt	d1
	bra.w	la_gravar
	sle	d1
	bra.w	la_gravar

la_gravar:
	move.w	sr, d3
	bsr	la_flags
	bsr	la_escrever
la_fim:
	moveq	#0, d0
	move.b	E_TAM(a4), d0
	add.l	d0, 62(a6)			| pula a instrucao original inteira
	moveq	#0, d1
| d1 = bytes que a instrucao tirou da pilha do jogo com (a7)+: o SR e o PC
| sobem junto
la_sair:
	movea.l	(LA_SP).l, a0
	adda.w	d1, a0
	move.w	60(a6), (a0)
	move.l	62(a6), 2(a0)
	move.l	a0, (LA_SP).l
	movem.l	(sp)+, d0-d7/a0-a6
	movea.l	(LA_SP).l, sp
	rte

| flags do programa (byte baixo de d3) no SR do quadro, como word; usa d4
la_flags:
	move.w	60(a6), d4
	move.b	d3, d4
	move.w	d4, 60(a6)
	rts

| topo da pilha do programa (o a7 de antes da excecao) em a0
la_pilha_jogo:
	movea.l	(LA_SP).l, a0
	addq.l	#6, a0
	rts

| $A130F1 bit 0: SRAM no lugar do comeco da ROM ($200000). A SDRAM so tem
| um lugar, entao a SRAM fica guardada em BANCO_GUARDA e as duas trocam.
la_banco:
	bsr	la_fonte
	move.w	60(a6), ccr			| flags como as de um move.b
	tst.b	d0
	move.w	sr, d3
	bsr	la_flags
	.ifdef	VIGIA
	andi.w	#1, d0
	cmp.w	(VIGIA_DADOS + V_BANCO).l, d0
	beq.s	2f
	move.w	d0, (VIGIA_DADOS + V_BANCO).l
	lea	(0x200000).l, a0
	lea	(BANCO_GUARDA).l, a1
	move.w	(VIGIA_DADOS + V_BANCO_LONGS).l, d1
	subq.w	#1, d1
1:	move.l	(a0), d2
	move.l	(a1), (a0)+
	move.l	d2, (a1)+
	dbra	d1, 1b
2:
	.endif
	bra	la_fim

| move.w/move.l (ops impares sao word):
| 17 e 18, disparo de DMA (analisar_dma.py): no RK2500 o Z80 lendo o
| barramento durante o DMA corrompe os dois. Para o Z80 (se o jogo ainda
| nao parou), faz o move na porta do VDP (o 68000 espera o DMA acabar) e
| solta o Z80.
| 19 e 20, escrita de word na SRAM: o RK2500 grava normal, so falta avisar
| o vigia que tem save novo.
| As flags saem como as do move. Fonte (a7)+ sobe o quadro da excecao: a
| pilha do programa anda.
la_dma:
	ori.w	#0x0700, sr
	moveq	#2, d6
	btst	#0, d7
	bne.s	1f
	moveq	#4, d6
1:	bsr	la_dma_fonte			| d0 = valor, d1 = bytes tirados de a7
	move.w	d1, -(sp)
	move.b	E_DMODO(a4), d4
	move.b	E_DREG(a4), d5
	bsr	la_endereco_n			| a0 = destino
	cmpi.b	#OP_SRAM_W, d7			| word nos pinos do EEPROM
	bne.s	1f
	tst.w	(EE_EST + EE_ATIVO).l
	beq.s	1f
	bsr	la_na_sram
	bne.s	1f
	move.b	d0, d1
	bsr	ee_linhas
	moveq	#0, d2
	move.w	60(a6), ccr
	tst.w	d0
	bra.s	5f
1:	moveq	#0, d2
	cmpi.b	#OP_SRAM_W, d7
	bcc.s	2f
	btst	#0, (0xA11100).l		| 0: o barramento ja e do 68000
	beq.s	2f
	move.w	#0x100, (0xA11100).l
	move.w	#255, d3
3:	btst	#0, (0xA11100).l
	dbeq	d3, 3b
	moveq	#1, d2
2:	move.w	60(a6), ccr
	cmpi.b	#4, d6
	bne.s	4f
	move.l	d0, (a0)
	tst.l	d0
	bra.s	5f
4:	move.w	d0, (a0)
	tst.w	d0
5:	move.w	sr, d3
	bsr	la_flags			| N e Z do valor, V e C zerados
	tst.b	d2
	beq.s	6f
	move.w	#0, (0xA11100).l
6:	cmpi.b	#OP_SRAM_W, d7
	bcs.s	9f
	bsr	la_marcar
9:	move.w	(sp)+, d1
	moveq	#0, d0
	move.b	E_TAM(a4), d0
	add.l	d0, 62(a6)
	bra	la_sair
| fonte do move de word/long em d0; d1 = bytes tirados da pilha com (a7)+
la_dma_fonte:
	move.b	E_SMODO(a4), d4
	move.b	E_SREG(a4), d5
	andi.w	#7, d5
	moveq	#0, d0
	cmpi.b	#9, d4				| clr
	beq.s	9f
	cmpi.b	#3, d4
	bne.s	1f
	cmpi.w	#7, d5
	bne.s	1f
	bsr	la_pilha_jogo			| (a7)+
	bsr.s	la_dma_ler
	move.w	d6, d1
	rts
1:	cmpi.b	#1, d4
	bhi.s	2f
	lsl.w	#2, d5
	move.l	0(a6, d5.w), d0			| Dn
	tst.b	d4
	beq.s	9f
	move.l	32(a6, d5.w), d0		| An (a7: a pilha de antes)
	cmpi.w	#28, d5
	bne.s	9f
	bsr	la_pilha_jogo
	move.l	a0, d0
9:	moveq	#0, d1
	rts
2:	cmpi.b	#7, d4
	bne.s	3f
	cmpi.w	#4, d5
	bne.s	3f
	move.w	(a3)+, d0			| imediato
	cmpi.b	#4, d6
	bne.s	8f
	swap	d0
	move.w	(a3)+, d0
8:	moveq	#0, d1
	rts
3:	bsr.s	la_endereco_n
	bsr.s	la_dma_ler
	moveq	#0, d1
	rts
la_dma_ler:
	cmpi.b	#4, d6
	bne.s	1f
	move.l	(a0), d0
	rts
1:	move.w	(a0), d0
	rts

| endereco de um acesso de d6 bytes: (An)+ e -(An) andam d6, nao 1
la_endereco_n:
	bsr	la_endereco
	cmpi.b	#3, d4
	beq.s	1f
	cmpi.b	#4, d4
	bne.s	2f
	move.l	d6, d3				| -(An): la_endereco voltou 1
	subq.l	#1, d3
	lsl.w	#2, d5
	sub.l	d3, 32(a6, d5.w)
	suba.w	d3, a0
	rts
1:	move.l	d6, d3				| (An)+: la_endereco andou 1
	subq.l	#1, d3
	lsl.w	#2, d5
	add.l	d3, 32(a6, d5.w)
2:	rts

| movep.w/.l Dn,d16(An): bytes do mais alto, em enderecos +2; sem flags
la_movep:
	moveq	#0, d0
	move.b	E_SREG(a4), d0
	lsl.w	#2, d0
	move.l	0(a6, d0.w), d4
	moveq	#0, d5
	move.b	E_DREG(a4), d5
	bsr	la_valor_an
	adda.w	(a3), a0
	moveq	#3, d6
	cmpi.b	#OP_MOVEP_L, d7
	beq.s	1f
	moveq	#1, d6
	swap	d4
1:	rol.l	#8, d4
	move.b	d4, d1
	bsr	la_escrever
	addq.l	#2, a0
	dbra	d6, 1b
	bra.w	la_fim

| d1 em (a0); na SRAM, como word
la_escrever:
	bsr.s	la_na_sram
	bne.s	3f
	tst.w	(EE_EST + EE_ATIVO).l
	bne	ee_byte
	btst	#0, d2
	beq.s	1f
	move.w	-1(a0), d3			| impar: byte baixo da word
	move.b	d1, d3
	move.w	d3, -1(a0)
	bra.s	la_sujo
1:	move.w	(a0), d3			| par: byte alto
	ror.w	#8, d3
	move.b	d1, d3
	ror.w	#8, d3
	move.w	d3, (a0)
	bra.s	la_sujo
3:	move.b	d1, (a0)
	rts

| a0 na SRAM: Z ligado, d2 = endereco de 24 bits
la_na_sram:
	move.l	a0, d2
	andi.l	#0xffffff, d2
	cmpi.l	#SRAM_INI, d2
	bcs.s	1f
	cmpi.l	#SRAM_FIM, d2
	bcc.s	1f
	ori.b	#4, ccr
	rts
1:	andi.b	#0xfb, ccr
	rts

la_marcar:
	tst.w	(EE_EST + EE_ATIVO).l		| no EEPROM, quem marca e a gravacao no chip
	bne.s	1f
	bsr.s	la_na_sram
	beq.s	la_sujo
1:	rts
la_sujo:
	.ifdef	VIGIA
	move.w	#1, (VIGIA_DADOS + V_SUJO).l	| residente.s: tem save novo
	clr.w	(VIGIA_DADOS + V_QUIETOS).l
	.endif
	rts

| fonte em d0: 8 = valor pronto no registrador, 9 = nenhuma, 0 = Dn,
| 7/4 = imediato (byte baixo da word), resto = memoria
la_fonte:
	move.b	E_SMODO(a4), d2
la_fonte_de_novo:
	move.b	E_SREG(a4), d5
	cmpi.b	#8, d2
	bne.s	1f
	move.b	d5, d0
	rts
1:	cmpi.b	#9, d2
	bne.s	2f
	rts
2:	tst.b	d2
	bne.s	3f
	andi.w	#7, d5
	lsl.w	#2, d5
	move.b	3(a6, d5.w), d0
	rts
3:	cmpi.b	#7, d2
	bne.s	4f
	cmpi.b	#4, d5
	bne.s	4f
	move.w	(a3)+, d0
	rts
4:	move.b	d2, d4
	bsr.s	la_endereco
	move.b	(a0), d0
	rts

| valor de An (d5) em a0; a7 e a pilha de antes da excecao
la_valor_an:
	andi.w	#7, d5
	cmpi.w	#7, d5
	bne.s	1f
	bra	la_pilha_jogo
1:	move.w	d5, d3
	lsl.w	#2, d3
	movea.l	32(a6, d3.w), a0
	rts

| endereco efetivo (modo d4, registrador d5) em a0; (An)+ e -(An) mudam o
| registrador no quadro
la_endereco:
	andi.w	#7, d4
	cmpi.w	#7, d4
	beq.s	la_modo7
	bsr.s	la_valor_an
	move.w	d5, d3
	lsl.w	#2, d3
	cmpi.w	#3, d4
	bne.s	1f
	addq.l	#1, 32(a6, d3.w)		| (An)+
	rts
1:	cmpi.w	#4, d4
	bne.s	2f
	subq.l	#1, 32(a6, d3.w)		| -(An)
	subq.l	#1, a0
	rts
2:	cmpi.w	#5, d4
	bne.s	3f
	adda.w	(a3)+, a0			| d16(An)
	rts
3:	cmpi.w	#6, d4
	beq.s	la_indice			| d8(An,Xn)
	rts					| (An)
la_modo7:
	andi.w	#7, d5
	bne.s	1f
	movea.w	(a3)+, a0			| abs.w
	rts
1:	cmpi.w	#1, d5
	bne.s	2f
	movea.l	(a3)+, a0			| abs.l
	rts
	| relativo ao PC: a base e o endereco da word de extensao no programa
2:	move.l	a3, d3
	sub.l	a4, d3
	subq.l	#E_EXT - 2, d3
	movea.l	a5, a0
	adda.l	d3, a0
	cmpi.w	#2, d5
	bne.s	la_indice
	adda.w	(a3)+, a0			| d16(PC)
	rts
| d8(base,Xn): word de extensao com D/A, registrador, W/L e deslocamento
la_indice:
	move.w	(a3)+, d2
	move.w	d2, d3
	rol.w	#4, d3
	andi.w	#0x0f, d3
	lsl.w	#2, d3				| d0-d7 e a0-a6 seguidos no quadro
	move.l	0(a6, d3.w), d3
	btst	#11, d2
	bne.s	1f
	ext.l	d3
1:	adda.l	d3, a0
	ext.w	d2
	adda.w	d2, a0
	rts
| -- EEPROM serial (I2C), nos jogos que salvam num 24Cxx e nao em SRAM.
| A escrita do jogo nos pinos (SCL e SDA) e um passo do protocolo: START,
| STOP e os bits nas bordas do SCL. O bit que o chip poe no SDA fica gravado
| no endereco escrito (e no EE_LEITURA), em word: a leitura do jogo e normal,
| sem patch. So um byte que muda na memoria do chip marca o save sujo.

| byte d1 escrito em a0 (la_escrever)
ee_byte:
	tst.w	(EE_EST + EE_SO_IMPAR).l
	beq.s	ee_linhas
	move.l	a0, d2
	btst	#0, d2
	bne.s	ee_linhas
	rts

| os pinos no byte d1, escrito em a0
ee_linhas:
	movem.l	d0-d5/a0-a2, -(sp)
	lea	(EE_EST).l, a1
	addq.w	#1, EE_ESCRITAS(a1)
	move.w	EE_SCL_BIT(a1), d2
	btst	d2, d1
	sne	d3
	andi.w	#1, d3
	move.w	d3, EE_SCL(a1)
	move.w	EE_SDA_BIT(a1), d2
	btst	d2, d1
	sne	d3
	andi.w	#1, d3
	move.w	d3, EE_SDA(a1)
	bsr.s	ee_passo
	move.w	EE_SCL(a1), EE_SCL_ANT(a1)
	move.w	EE_SDA(a1), EE_SDA_ANT(a1)
	bsr	ee_saida
	move.w	EE_OUT_BIT(a1), d2
	lsl.w	d2, d0
	move.l	a0, d2
	bclr	#0, d2
	movea.l	d2, a2
	move.w	d0, (a2)
	move.l	EE_LEITURA(a1), d2
	beq.s	1f
	bclr	#0, d2
	movea.l	d2, a2
	move.w	d0, (a2)
1:	movem.l	(sp)+, d0-d5/a0-a2
	rts

| um passo com o SCL e o SDA novos e os de antes
ee_passo:
	move.w	EE_ESTADO(a1), d0
	tst.w	EE_SCL_ANT(a1)
	bne.s	2f
	tst.w	EE_SCL(a1)
	bne	ee_subiu
	rts
2:	tst.w	EE_SCL(a1)
	beq	ee_desceu
	move.w	EE_SDA_ANT(a1), d2		| SCL alto: o SDA mudando e START ou STOP
	cmp.w	EE_SDA(a1), d2
	beq.s	9f
	tst.w	d2
	beq.s	3f
	cmpi.w	#ES_PARADO, d0			| START
	beq.s	9f
	clr.w	EE_CICLOS(a1)
	cmpi.w	#7, EE_ADR_BITS(a1)
	bne.s	1f
	clr.w	EE_PALAVRA(a1)
	move.w	#ES_PALAVRA7, EE_ESTADO(a1)
	rts
1:	clr.l	EE_DEV(a1)
	move.w	#ES_DISPOSITIVO, EE_ESTADO(a1)
9:	rts
3:	tst.w	d0				| STOP
	beq.s	9b
	move.w	#ES_ESPERA, EE_ESTADO(a1)
	rts

| SCL 1 -> 0: proximo bit; depois do ACK, o que vem depois do byte
ee_desceu:
	cmpi.w	#ES_PARADO, d0
	bls.s	9f
	cmpi.w	#9, EE_CICLOS(a1)
	bcc.s	1f
	addq.w	#1, EE_CICLOS(a1)
9:	rts
1:	move.w	#1, EE_CICLOS(a1)
	cmpi.w	#ES_PALAVRA7, d0
	bne.s	2f
	tst.w	EE_RW(a1)
	bne.s	5f
	bra.s	4f
2:	cmpi.w	#ES_DISPOSITIVO, d0
	bne.s	3f
	move.l	EE_DEV(a1), d2
	move.w	EE_ADR_BITS(a1), d3
	lsl.l	d3, d2
	move.l	d2, EE_DEV(a1)
	tst.w	EE_RW(a1)
	bne.s	5f
	clr.w	EE_PALAVRA(a1)
	move.w	#ES_BAIXO, EE_ESTADO(a1)
	cmpi.w	#16, d3
	bne.s	9b
	move.w	#ES_ALTO, EE_ESTADO(a1)
	rts
3:	cmpi.w	#ES_ALTO, d0
	bne.s	6f
	move.w	#ES_BAIXO, EE_ESTADO(a1)
	rts
6:	cmpi.w	#ES_BAIXO, d0
	bne.s	9b				| GRAVAR e LER continuam
4:	clr.w	EE_BUFFER(a1)
	move.w	#ES_GRAVAR, EE_ESTADO(a1)
	rts
5:	move.w	#ES_LER, EE_ESTADO(a1)
	rts

| SCL 0 -> 1: o chip le o SDA
ee_subiu:
	cmpi.w	#ES_PARADO, d0
	bls.s	9f
	move.w	EE_CICLOS(a1), d1
	move.w	EE_SDA(a1), d4
	cmpi.w	#ES_PALAVRA7, d0
	bne.s	2f
	cmpi.w	#8, d1				| 7 bits de endereco e o R/W
	beq.s	8f
	bhi.s	9f
	moveq	#7, d2
	sub.w	d1, d2
	lsl.w	d2, d4
	or.w	d4, EE_PALAVRA(a1)
9:	rts
8:	move.w	d4, EE_RW(a1)
	rts
2:	cmpi.w	#ES_DISPOSITIVO, d0
	bne.s	3f
	cmpi.w	#8, d1				| 1010, 3 bits de endereco e o R/W
	beq.s	8b
	bhi.s	9b
	cmpi.w	#4, d1
	bls.s	9b
	moveq	#7, d2
	sub.w	d1, d2
	lsl.l	d2, d4
	or.l	d4, EE_DEV(a1)
	rts
3:	cmpi.w	#ES_BAIXO, d0
	bhi.s	5f
	cmpi.w	#9, d1				| ALTO ou BAIXO: bits do endereco
	bcc.s	9b
	moveq	#8, d2
	cmpi.w	#ES_BAIXO, d0
	beq.s	4f
	moveq	#16, d2
4:	sub.w	d1, d2
	moveq	#1, d3
	lsl.l	d2, d3
	moveq	#0, d5
	move.w	EE_MASCARA(a1), d5
	cmp.l	d3, d5
	bcc.s	4f
	move.l	EE_DEV(a1), d5			| bit alem da memoria: sai do endereco do dispositivo
	lsr.l	#1, d5
	move.l	d5, EE_DEV(a1)
	rts
4:	lsl.l	d2, d4
	or.w	d4, EE_PALAVRA(a1)
	rts
5:	cmpi.w	#ES_LER, d0
	bne.s	6f
	cmpi.w	#9, d1				| ACK do jogo: 0 segue, 1 acaba
	bne.s	9b
	tst.w	d4
	beq.s	7f
	move.w	#ES_PARADO, EE_ESTADO(a1)
	rts
7:	move.w	EE_PALAVRA(a1), d2
	addq.w	#1, d2
	and.w	EE_MASCARA(a1), d2
	move.w	d2, EE_PALAVRA(a1)
	rts
6:	cmpi.w	#9, d1				| GRAVAR
	bcc.s	7f
	moveq	#8, d2
	sub.w	d1, d2
	lsl.w	d2, d4
	or.w	d4, EE_BUFFER(a1)
	rts
7:	addq.w	#1, EE_GRAVADOS(a1)
	bsr	ee_endereco			| o byte vai para a memoria do chip
	move.w	EE_BUFFER(a1), d3
	cmp.b	(a2), d3
	beq.s	8f
	move.l	a2, d2
	btst	#0, d2
	beq.s	1f
	move.w	-1(a2), d5
	move.b	d3, d5
	move.w	d5, -1(a2)
	bra.s	2f
1:	move.w	(a2), d5
	ror.w	#8, d5
	move.b	d3, d5
	ror.w	#8, d5
	move.w	d5, (a2)
2:	bsr	la_sujo
8:	clr.w	EE_BUFFER(a1)
	move.w	EE_PAGINA(a1), d3		| proximo endereco, dando a volta na pagina
	move.w	EE_PALAVRA(a1), d2
	move.w	d2, d5
	addq.w	#1, d5
	and.w	d3, d5
	not.w	d3
	and.w	d3, d2
	or.w	d5, d2
	move.w	d2, EE_PALAVRA(a1)
	rts

| a2 = byte da memoria do chip no endereco atual
ee_endereco:
	move.l	EE_DEV(a1), d2
	moveq	#0, d3
	move.w	EE_PALAVRA(a1), d3
	or.l	d3, d2
	move.w	EE_MASCARA(a1), d3
	and.l	d3, d2
	lea	(EE_DADOS).l, a2
	adda.l	d2, a2
	rts

| d0 = o bit que o chip poe no SDA
ee_saida:
	move.w	EE_CICLOS(a1), d1
	cmpi.w	#ES_LER, EE_ESTADO(a1)
	bne.s	1f
	cmpi.w	#9, d1
	bcc.s	2f
	bsr.s	ee_endereco
	moveq	#0, d0
	move.b	(a2), d0
	moveq	#8, d2
	sub.w	d1, d2
	lsr.w	d2, d0
	andi.w	#1, d0
	rts
1:	cmpi.w	#9, d1				| ACK de um byte recebido
	bne.s	2f
	moveq	#0, d0
	rts
2:	move.w	EE_SDA(a1), d0
	rts
linha_a_fim:
