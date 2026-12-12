| residente.s - o que fica dentro do jogo, em $4F0000 do espaco dele:
| linha_a.s (escrita de byte na SRAM) e o vigia, que salva no cartao
| sem esperar o Reset.
|
| linha_a marca a SRAM como suja. No vblank, depois de ESPERA quadros sem
| escrita, o vigia guarda a RAM do jogo na SDRAM, entrega o console ao
| lancador (_vigia_entrada, que grava como no Reset) e, na volta, restaura
| a RAM e segue para o vblank original do jogo.
| Os cheats de RAM (Action Replay) sao reescritos a cada quadro.
| Jogo que salva com escrita de word tambem e visto pela soma da SRAM,
| feita aos pedacos: mudou e ficou igual por uma volta inteira, salva. Ela
| pega as escritas de word que o .PAT nao tem.
| Os campos de VIGIA_DADOS sao a struct VigiaDados de lancador/vigia.c.

	.equ	VIGIA_DADOS, 0x4F1000
	.equ	VIGIA_RAM, 0x4E0000
	.equ	V_SUJO, 0
	.equ	V_QUIETOS, 2
	.equ	V_ORIGINAL, 4
	.equ	V_SP, 8
	.equ	V_MENU, 12
	.equ	V_ENTRADA, 16
	.equ	V_N_CODIGOS, 24
	.equ	V_CODIGOS, 28
	.equ	V_SOMA_INI, 284
	.equ	V_SOMA_FIM, 288
	.equ	V_SOMA_POS, 292
	.equ	V_SOMA_ACUM, 296
	.equ	V_SOMA_ANT, 300
	.equ	V_SOMA_GRAV, 304
	.equ	V_BANCO, 308
	.equ	V_BANCO_LONGS, 310
	.equ	BANCO_GUARDA, 0x4F8000
	.equ	ESPERA, 30
	.equ	SOMA_QUADRO, 64			| words somadas por quadro

	.set	VIGIA, 1
	.include "linha_a.s"
	.equ	VIGIA_REGS, LA_PILHA + 16	| d0-a6 do jogo enquanto o lancador salva

	.text
	.globl	vigia_vblank
	.globl	vigia_volta
	.globl	residente_fim
	.even
| vetor 30 do jogo
vigia_vblank:
	tst.w	(VIGIA_DADOS + V_N_CODIGOS).l
	beq.s	1f
	bsr.s	vigia_codigos
1:	tst.w	(VIGIA_DADOS + V_SUJO).l
	beq.s	2f
	addq.w	#1, (VIGIA_DADOS + V_QUIETOS).l
	cmpi.w	#ESPERA, (VIGIA_DADOS + V_QUIETOS).l
	bcc.w	vigia_salvar
2:	tst.l	(VIGIA_DADOS + V_SOMA_FIM).l
	beq.s	vigia_seguir
| a soma vai depois do vblank do jogo (que e quando ele faz DMA): um quadro
| de excecao falso faz o RTE dele voltar para vigia_depois
	pea	vigia_depois(pc)
	move.w	sr, -(sp)
vigia_seguir:
	move.l	(VIGIA_DADOS + V_ORIGINAL).l, -(sp)
	rts

vigia_depois:
	bsr.s	vigia_somar
	rte

| codigo: endereco (long), valor, 0 = word / 1 = byte
vigia_codigos:
	movem.l	d0/a0-a1, -(sp)
	lea	(VIGIA_DADOS + V_CODIGOS).l, a0
	move.w	(VIGIA_DADOS + V_N_CODIGOS).l, d0
	subq.w	#1, d0
2:	movea.l	(a0)+, a1
	tst.w	2(a0)
	bne.s	3f
	move.w	(a0), (a1)
	bra.s	4f
3:	move.b	1(a0), (a1)
4:	addq.l	#4, a0
	dbra	d0, 2b
	movem.l	(sp)+, d0/a0-a1
	rts

| um pedaco da soma por quadro; no fim da volta decide se salva
vigia_somar:
	movem.l	d0-d2/a0-a1, -(sp)
	lea	(VIGIA_DADOS).l, a1
	movea.l	V_SOMA_POS(a1), a0
	move.l	V_SOMA_ACUM(a1), d1
	move.l	V_SOMA_FIM(a1), d0
	sub.l	a0, d0				| bytes que faltam na volta
	ble.s	2f
	lsr.l	#1, d0
	cmpi.l	#SOMA_QUADRO, d0
	bls.s	1f
	moveq	#SOMA_QUADRO, d0
1:	subq.w	#1, d0
5:	add.w	(a0)+, d1
	rol.l	#1, d1
	dbra	d0, 5b
	move.l	a0, V_SOMA_POS(a1)
	move.l	d1, V_SOMA_ACUM(a1)
	bra.s	4f
2:	move.l	V_SOMA_INI(a1), V_SOMA_POS(a1)
	clr.l	V_SOMA_ACUM(a1)
	cmp.l	V_SOMA_GRAV(a1), d1
	beq.s	3f				| igual ao que esta no cartao
	cmp.l	V_SOMA_ANT(a1), d1
	bne.s	3f				| ainda mudando
	move.l	d1, V_SOMA_GRAV(a1)
	move.w	#1, V_SUJO(a1)
	move.w	#ESPERA, V_QUIETOS(a1)		| salva no proximo quadro
3:	move.l	d1, V_SOMA_ANT(a1)
4:	movem.l	(sp)+, d0-d2/a0-a1
	rts

vigia_salvar:
	move.w	#0x2700, sr
	movem.l	d0-d7/a0-a6, (VIGIA_REGS).l	| fora da pilha do jogo, que pode ser pequena
	clr.w	(VIGIA_DADOS + V_SUJO).l
	clr.w	(VIGIA_DADOS + V_QUIETOS).l
	move.l	sp, (VIGIA_DADOS + V_SP).l
	lea	0xff0000, a0
	lea	VIGIA_RAM, a1
	move.w	#0x3fff, d0
1:	move.l	(a0)+, (a1)+
	dbra	d0, 1b
	| trocar o mapeamento tira o jogo de baixo do PC: o trampolim vai na RAM
	lea	vigia_trampolim(pc), a0
	lea	0xff0000, a1
	moveq	#(vigia_trampolim_fim - vigia_trampolim) / 2 - 1, d0
2:	move.w	(a0)+, (a1)+
	dbra	d0, 2b
	move.l	(VIGIA_DADOS + V_MENU).l, d0
	movea.l	(VIGIA_DADOS + V_ENTRADA).l, a0
	jmp	0xff0000

vigia_trampolim:
	move.w	d0, (0xb01028).l		| 68K_END = lancador
	swap	d0
	move.w	d0, (0xb0102a).l
	jmp	(a0)
vigia_trampolim_fim:

| o lancador volta para ca com o jogo mapeado de novo
vigia_volta:
	lea	VIGIA_RAM, a0
	lea	0xff0000, a1
	move.w	#0x3fff, d0
1:	move.l	(a0)+, (a1)+
	dbra	d0, 1b
	movea.l	(VIGIA_DADOS + V_SP).l, sp
	movem.l	(VIGIA_REGS).l, d0-d7/a0-a6
	bra.w	vigia_seguir
residente_fim:
