| salto.s - entrega o console ao jogo na SDRAM
| Copia de Jogo_SaltarSDRAM_RAM ($3FA9C) da Tectoy. Roda de uma copia em
| $FF70C4 (jogo.c), porque depois de 68K_END o $000000 passa a ser o jogo.
|   void salto_jogo(u32 endereco_sdram)
	.text
	.globl	salto_jogo_ini
	.globl	salto_jogo_fim
	.even
salto_jogo_ini:
	move.l	4(sp), d0
	move.w	#0x2700, sr
	move.w	#0x0004, (0x0).w		| RK_SYS_MODE normal
	move.w	#0x8001, (0xa11310).l
	move.w	#0x0009, (0xb0100a).l		| JUMP_CTRL 9: executar da SDRAM
	move.w	(0xa1010c).l, d1
	andi.w	#0xf77b, d1
	move.w	d1, (0xa1010c).l
	move.w	(0xa10104).l, d1
	ori.w	#0x0884, d1
	move.w	d1, (0xa10104).l
	move.w	#0x0105, (0x5000e0).l		| FLASH_MODE normal
	move.w	#0x0000, (0xb0103c).l
	move.w	#0x0000, (0xb0103e).l
	move.w	d0, (0xb01028).l		| 68K_END = jogo
	swap	d0
	move.w	d0, (0xb0102a).l
	| o Z80 le 1 byte pelo banco (jogo.c); depois volta como a Tectoy deixa
	move.w	#0x0000, (0xa11100).l
	move.w	#0x0100, (0xa11200).l
	move.w	#2000, d1
4:	dbra	d1, 4b
	move.w	#0x0100, (0xa11100).l
	move.w	#0x0000, (0xa11200).l
	| zera a RAM menos esta rotina ($FF70C4-$FF78C3), como a Tectoy
	movea.l	#0xff0000, a0
1:	cmpa.l	#0xff70c4, a0
	bcs.s	2f
	cmpa.l	#0xff78c4, a0
	bcs.s	3f
2:	clr.w	(a0)
3:	addq.l	#2, a0
	cmpa.l	#0xffffff, a0
	bls.s	1b
	suba.l	a0, a0				| SP e PC dos vetores do jogo
	movea.l	(a0), sp
	movea.l	4(a0), a1
	jmp	(a1)
salto_jogo_fim:

| Volta ao jogo depois do save do vigia (residente.s), da RAM tambem.
|   void salto_volta(u32 endereco_sdram, u32 volta)
	.globl	salto_volta_ini
	.globl	salto_volta_fim
	.even
salto_volta_ini:
	move.l	4(sp), d0
	movea.l	8(sp), a0
	move.w	#0x2700, sr
	move.w	#0x0004, (0x0).w		| RK_SYS_MODE normal
	move.w	#0x8001, (0xa11310).l		| como o salto_jogo deixou
	move.w	#0x0000, (0xb0103c).l		| a janela usada no save
	move.w	#0x0000, (0xb0103e).l
	move.w	d0, (0xb01028).l		| 68K_END = jogo
	swap	d0
	move.w	d0, (0xb0102a).l
	jmp	(a0)
salto_volta_fim:
