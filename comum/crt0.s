| crt0.s - vetores, cabecalho, .data/.bss e chamada de main
| Cada projeto tem um cabecalho.inc com os campos $110-$18D (as -I <projeto>).

	.section .vetores, "ax"
	.long	_pilha_topo		| 0 SSP
	.long	_start			| 1 PC
	.irp	n,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
	.long	_exc\n
	.endr
	.rept	4
	.long	_int_vazia		| 24-27 interrupcoes (nao usamos)
	.endr
	.long	_int_hblank		| 28: interrupcao de linha (hint_rotina)
	.long	_int_vazia		| 29
	.long	_int_vblank		| 30: VBlank (vint_rotina)
	.long	_int_vazia		| 31
	.rept	32
	.long	_exc_trap		| 32-63
	.endr

	.section .cabecalho, "a"
	.ascii	"SEGA MEGA DRIVE "		| $100
	.include "cabecalho.inc"		| $110-$18D
	.short	0				| $18E checksum: o firmware nao confere
	.ascii	"J               "		| $190 I/O
	.long	0x00000000			| $1A0 inicio da ROM
	.long	0x0001EFFF			| $1A4 fim (o Makefile completa ate $1F000)
	.long	0x00FF0000			| $1A8 RAM
	.long	0x00FFFFFF			| $1AC
	.ascii	"            "			| $1B0 SRAM
	.ascii	"            "			| $1BC modem
	.ascii	"                                        "	| $1C8 notas
	.ascii	"JUE             "		| $1F0 regiao

	.section .text.inicio, "ax"
	.globl	_start
_start:
	move.w	#0x2700, sr
	movea.l	#_pilha_topo, sp
	| TMSS so existe se a versao do hardware for diferente de 0
	move.b	(0xa10001).l, d0
	andi.b	#0x0f, d0
	beq.s	1f
	move.l	#0x53454741, (0xa14000).l	| "SEGA"
1:	move.w	(0xc00004).l, d0		| limpa pendencias do VDP
	bsr.s	_iniciar_memoria
	jsr	main
6:	bra.s	6b

| copia .data (e o codigo da RAM) e zera .bss
	.globl	_iniciar_memoria
_iniciar_memoria:
	lea	_data_carga, a0
	lea	_data_inicio, a1
	lea	_data_fim, a2
2:	cmpa.l	a2, a1
	bcc.s	3f
	move.w	(a0)+, (a1)+
	bra.s	2b
3:	lea	_bss_inicio, a1
	lea	_bss_fim, a2
4:	cmpa.l	a2, a1
	bcc.s	5f
	clr.w	(a1)+
	bra.s	4b
5:	rts

| Excecoes: tela vermelha com vetor, PC e etapa (erro_cpu em md.c).
| A entrada fica na RAM: se o erro vier de um trecho com o 68K no clock
| rapido (SD, janela da SDRAM), codigo da ROM quebra. Ela volta o clock
| ao normal antes de pular para a ROM.
	.section .ram_codigo, "ax"
	.irp	n,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
_exc\n:	move.w	#\n, -(sp)
	bra.w	_excecao
	.endr
_exc_trap:
	move.w	#32, -(sp)
	bra.w	_excecao

| interrupcao de linha: segue para hint_rotina (padrao: so volta)
	.globl	hint_rotina
_int_hblank:
	move.l	(hint_rotina).l, -(sp)
	rts

| VBlank: segue para vint_rotina (padrao: so volta)
	.globl	vint_rotina
_int_vblank:
	move.l	(vint_rotina).l, -(sp)
	rts

_excecao:
	move.w	#0x2700, sr
	move.w	#0x0017, (0x0).w		| RK_SYS_MODE programacao: libera o clock
	move.w	#0x0503, (0xb0001a).l		| RK_M68K_CLK normal
	jmp	_excecao_rom

	.section .text.inicio, "ax"
_excecao_rom:
	movea.l	sp, a0
	moveq	#0, d0
	move.w	(a0)+, d0			| vetor
	movea.l	#_pilha_topo, sp		| a pilha antiga pode estar ruim
	move.l	a0, -(sp)			| quadro da excecao
	move.l	d0, -(sp)
	jsr	erro_cpu
7:	bra.s	7b

	.globl	_int_vazia
_int_vazia:
	rte

	.data
	.even
hint_rotina:
	.long	_int_vazia
vint_rotina:
	.long	_int_vazia
