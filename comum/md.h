/* md.h - hardware padrao do Mega Drive: VDP, texto, controle, Z80, YM2612, PSG */
#ifndef MD_H
#define MD_H

#include "tipos.h"

/* -- VDP */
#define VDP_DATA16  REG16(0xC00000)
#define VDP_DATA32  REG32(0xC00000)
#define VDP_CTRL16  REG16(0xC00004)
#define VDP_CTRL32  REG32(0xC00004)

#define VDP_ST_VBLANK  0x0008
#define VDP_ST_PAL     0x0001

/* 0000 BBB0 GGG0 RRR0, r/g/b de 0 a 7 */
#define COR(r, g, b) ((u16)((((b) & 7) << 9) | (((g) & 7) << 5) | (((r) & 7) << 1)))

#define PLANO_A     0xC000
#define PLANO_B     0xE000
#define PLANO_LARG  64

void vdp_init(void);
void vdp_reg(u8 reg, u8 val);
void vdp_vram_endereco(u16 end);
void vdp_cram_endereco(u16 end);
void vdp_cor(u8 indice, u16 cor);           /* indice 0..63 */
void vdp_tela(u8 ligada);
void vdp_esperar_vblank(void);              /* espera o inicio do proximo vblank */
void esperar_quadros(u16 n);
u8   vdp_eh_pal(void);

/* -- texto: fonte 8x8 a partir do tile TEXTO_TILE0, uma paleta por cor */
#define TEXTO_TILE0 16
#define BRANCO  0
#define AMARELO 1
#define CIANO   2
#define CINZA   3
void texto_init(void);
void texto_cores(u16 fundo);                /* as 4 cores acima */
void texto(u8 x, u8 y, u8 pal, const char *s);
void texto_hex(u8 x, u8 y, u8 pal, u16 v, u8 digitos);
void texto_hex6(u8 x, u8 y, u8 pal, u32 v);
void texto_dec(u8 x, u8 y, u8 pal, u32 v, u8 largura);   /* alinhado a direita */
void texto_limpar_linha(u8 y);
void texto_limpar_linhas(u8 de, u8 ate);   /* "ate" nao incluso */

/* -- controle de 3 botoes na porta 1 */
#define BTN_CIMA   0x01
#define BTN_BAIXO  0x02
#define BTN_ESQ    0x04
#define BTN_DIR    0x08
#define BTN_B      0x10
#define BTN_C      0x20
#define BTN_A      0x40
#define BTN_START  0x80
void pad_init(void);
u8   pad_ler(void);

/* -- Z80 */
#define Z80_RAM     ((volatile u8 *)0xA00000)
#define Z80_BUSREQ  REG16(0xA11100)
/* YM2612 parte I, visto pelo 68K com o barramento do Z80 */
#define YM_STATUS   REG8(0xA04000)
#define YM_ENDERECO REG8(0xA04000)
#define YM_DADO     REG8(0xA04001)
#define Z80_RESET   REG16(0xA11200)
void z80_pedir_barramento(void);
void z80_liberar_barramento(void);
void z80_reset(u8 segurar);                 /* 1 = segura em reset */
void z80_carregar(const u8 *prog, u16 tam); /* deixa o Z80 em reset */
/* "di; halt". Sem isso o Z80 roda o lixo que o firmware deixou e estraga a
 * VRAM e a RAM do 68K. Todo programa chama no inicio. */
void z80_seguro(void);

/* -- YM2612 (precisa do barramento do Z80) */
void ym_escrever(u8 parte, u8 reg, u8 val);

/* -- PSG */
#define PSG_PORTA REG8(0xC00011)
void psg_silenciar(void);

/* -- tela de erro da CPU (chamada pelo crt0); mostra a ultima etapa marcada */
extern const char *volatile depuracao_etapa;
void erro_cpu(u32 vetor, u16 *quadro);

#endif
