/* tipos.h - tipos e macros basicos */
#ifndef TIPOS_H
#define TIPOS_H

typedef unsigned char  u8;
typedef signed char    s8;
typedef unsigned short u16;
typedef signed short   s16;
typedef unsigned long  u32;
typedef signed long    s32;

#define NULL ((void *)0)

#define REG8(a)  (*(volatile u8 *)(a))
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))

/* buffers grandes sem valor inicial ($FF8000-$FFEFFF, ver md.ld) */
#define RAM_ALTA __attribute__((section(".ram_alta")))

/* codigo copiado para a RAM no boot. Obrigatorio para tudo que mexe em
 * RK_JUMP_CTRL: enquanto a janela da SDRAM esta aberta, a ROM some. */
#define NA_RAM __attribute__((section(".ram_codigo"), noinline))

#endif
