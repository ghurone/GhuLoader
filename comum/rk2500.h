/* rk2500.h - registradores do SoC RedKid 2500 (ver docs/registradores.md)
 * [?] = funcao nao confirmada */
#ifndef RK2500_H
#define RK2500_H

#include "tipos.h"

/* -- clocks */
#define RK_SYS_0010         REG16(0xB00010)  /* [?] */
#define RK_Z80_CLK          REG16(0xB00012)  /* Tectoy/Neto $0607 */
#define RK_SYS_0014         REG16(0xB00014)  /* [?] $015F */
#define RK_PSG_FREQ         REG16(0xB00018)  /* Tectoy/Neto $0077 */
#define RK_M68K_CLK         REG16(0xB0001A)  /* Tectoy $0803, Neto $0003 */

/* -- video, regiao, memoria */
#define RK_TV_FORMAT        REG16(0xB01000)  /* $03A0 LCD, $0425 PAL-M, $0420/$04A0 NTSC, $04A6 PAL */
#define RK_TV_1002          REG16(0xB01002)
#define RK_TV_1004          REG16(0xB01004)
#define RK_TV_SUBCARRIER    REG16(0xB01006)
#define RK_SYS_1008         REG16(0xB01008)  /* [?] $FF07 60 Hz / $FF0D 50 Hz */
#define RK_JUMP_CTRL        REG16(0xB0100A)
#define RK_REGION_A         REG16(0xB0100C)  /* bit 2: PAL */
#define RK_TV_1014          REG16(0xB01014)
#define RK_TV_POS           REG16(0xB01016)
#define RK_TV_VOFFSET       REG16(0xB01018)
#define RK_TV_101A          REG16(0xB0101A)  /* [?] $122 60 Hz / $12C 50 Hz */
#define RK_REGION_B         REG16(0xB0101E)  /* bit 0: desliga o DMA fill do VDP; bit 2: Japao */
/* endereco da SDRAM que o 68K ve em $000000 */
#define RK_68K_END_BAIXO    REG16(0xB01028)
#define RK_68K_END_ALTO     REG16(0xB0102A)
/* endereco da SDRAM na janela $400000-$4FFFFF (ativa so com JUMP_CTRL = $10) */
#define RK_SDRAM_END_ALTO   REG16(0xB0103C)
#define RK_SDRAM_END_BAIXO  REG16(0xB0103E)
#define RK_FM_FREQ          REG16(0xB01054)  /* byte alto = divisor */
#define RK_MODEL_ID         REG16(0xB01080)  /* [?] */

#define RK_SDRAM_CTR        REG16(0x500004)
#define RK_FLASH_MODE       REG16(0x5000E0)  /* $105 normal */
#define RK_IO_1310          REG16(0xA11310)  /* $8001 destrava, $8000 trava */

/* RK_SYS_MODE fica no endereco 0 (o gcc trataria como ponteiro nulo).
 * $0017 = programacao (clocks liberados), $0004 = normal. */
static inline void rk_sys_mode(u16 v)
{
    __asm__ volatile ("move.w %0,(0).w" : : "d"(v) : "memory");
}

/* sempre inline: chamada de funcao NA_RAM, nao pode virar um "jsr" para a ROM */
static inline __attribute__((always_inline)) void rk_jump_ctrl(u16 v)
{
    RK_IO_1310 = 0x8001;
    RK_JUMP_CTRL = v;
    RK_IO_1310 = 0x8000;
}

/* Trecho critico como a Tectoy faz: sem interrupcoes, Z80 fora do barramento
 * e 68K no clock rapido (2). Funcoes NA_RAM. */
typedef struct { u16 sr, clk; u8 z80_rodava; } RkRapido;
void rk_rapido_entrar(RkRapido *c);
void rk_rapido_sair(const RkRapido *c);

#endif
