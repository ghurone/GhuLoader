/* md.c - hardware padrao do Mega Drive */
#include "md.h"

extern const unsigned char fonte8x8[96][8];

/* -- VDP */
#define CMD_VRAM_ESCRITA  0x40000000UL
#define CMD_CRAM_ESCRITA  0xC0000000UL
#define CMD_VSRAM_ESCRITA 0x40000010UL

static void vdp_endereco(u32 cmd, u16 end)
{
    VDP_CTRL32 = cmd | ((u32)(end & 0x3FFF) << 16) | (end >> 14);
}

void vdp_reg(u8 reg, u8 val)      { VDP_CTRL16 = 0x8000 | ((u16)reg << 8) | val; }
void vdp_vram_endereco(u16 end)   { vdp_endereco(CMD_VRAM_ESCRITA, end); }
void vdp_cram_endereco(u16 end)   { vdp_endereco(CMD_CRAM_ESCRITA, end); }

static void vdp_zerar(u32 cmd, u16 words)
{
    vdp_endereco(cmd, 0);
    while (words--) VDP_DATA16 = 0;
}

void vdp_cor(u8 indice, u16 cor)
{
    vdp_cram_endereco((u16)indice * 2);
    VDP_DATA16 = cor;
}

void vdp_tela(u8 ligada)
{
    vdp_reg(1, ligada ? 0x44 : 0x04);   /* mode 5, sem VInt, sem DMA */
}

u8 vdp_eh_pal(void)
{
    return (VDP_CTRL16 & VDP_ST_PAL) ? 1 : 0;
}

void vdp_esperar_vblank(void)
{
    while (VDP_CTRL16 & VDP_ST_VBLANK) ;
    while (!(VDP_CTRL16 & VDP_ST_VBLANK)) ;
}

void esperar_quadros(u16 n)
{
    while (n--) vdp_esperar_vblank();
}

void vdp_init(void)
{
    (void)VDP_CTRL16;
    vdp_reg(0, 0x04);           /* sem HInt */
    vdp_reg(1, 0x04);           /* tela desligada */
    vdp_reg(2, PLANO_A >> 10);
    vdp_reg(3, 0xB000 >> 10);   /* janela */
    vdp_reg(4, PLANO_B >> 13);
    vdp_reg(5, 0xD800 >> 9);    /* sprites */
    vdp_reg(6, 0x00);
    vdp_reg(7, 0x00);
    vdp_reg(10, 0xFF);
    vdp_reg(11, 0x00);
    vdp_reg(12, 0x81);          /* H40 */
    vdp_reg(13, 0xFC00 >> 10);  /* hscroll */
    vdp_reg(14, 0x00);
    vdp_reg(15, 0x02);
    vdp_reg(16, 0x01);          /* planos 64x32 */
    vdp_reg(17, 0x00);
    vdp_reg(18, 0x00);
    vdp_zerar(CMD_VRAM_ESCRITA, 0x8000);
    vdp_zerar(CMD_CRAM_ESCRITA, 64);
    vdp_zerar(CMD_VSRAM_ESCRITA, 40);
}

/* -- texto */
void texto_init(void)
{
    u16 c, l, b;
    vdp_vram_endereco(TEXTO_TILE0 * 32);
    for (c = 0; c < 96; c++) {
        for (l = 0; l < 8; l++) {
            u8 bits = fonte8x8[c][l];
            u16 w0 = 0, w1 = 0;
            for (b = 0; b < 4; b++) {
                if (bits & (0x80 >> b)) w0 |= 1 << (12 - 4 * b);
                if (bits & (0x08 >> b)) w1 |= 1 << (12 - 4 * b);
            }
            VDP_DATA16 = w0;
            VDP_DATA16 = w1;
        }
    }
}

void texto_cores(u16 fundo)
{
    vdp_cor(0, fundo);
    vdp_cor(1, COR(7, 7, 7));
    vdp_cor(17, COR(7, 6, 1));
    vdp_cor(33, COR(2, 6, 7));
    vdp_cor(49, COR(4, 4, 5));
}

void texto(u8 x, u8 y, u8 pal, const char *s)
{
    u16 attr = (u16)(pal & 3) << 13;
    vdp_vram_endereco(PLANO_A + ((u16)y * PLANO_LARG + x) * 2);
    while (*s) {
        u8 c = (u8)*s++;
        if (c < 32 || c > 127) c = '?';
        VDP_DATA16 = attr | (TEXTO_TILE0 + c - 32);
    }
}

void texto_hex(u8 x, u8 y, u8 pal, u16 v, u8 digitos)
{
    char buf[5];
    u8 i;
    if (digitos > 4) digitos = 4;
    for (i = 0; i < digitos; i++) {
        u8 n = (v >> ((digitos - 1 - i) * 4)) & 0xF;
        buf[i] = n < 10 ? '0' + n : 'A' + n - 10;
    }
    buf[digitos] = 0;
    texto(x, y, pal, buf);
}

void texto_hex6(u8 x, u8 y, u8 pal, u32 v)
{
    texto_hex(x, y, pal, (u16)(v >> 16), 2);
    texto_hex(x + 2, y, pal, (u16)v, 4);
}

void texto_dec(u8 x, u8 y, u8 pal, u32 v, u8 largura)
{
    char buf[12];
    u8 i = 11;
    buf[i] = 0;
    do {
        buf[--i] = '0' + (char)(v % 10);
        v /= 10;
    } while (v && i > 0);
    while (11 - i < largura && i > 0)
        buf[--i] = ' ';
    texto(x, y, pal, &buf[i]);
}

void texto_limpar_linha(u8 y)
{
    u8 x;
    vdp_vram_endereco(PLANO_A + (u16)y * PLANO_LARG * 2);
    for (x = 0; x < 40; x++)
        VDP_DATA16 = 0;
}

void texto_limpar_linhas(u8 de, u8 ate)
{
    while (de < ate) texto_limpar_linha(de++);
}

/* -- controle */
#define PAD1_DADOS REG8(0xA10003)
#define PAD1_CTRL  REG8(0xA10009)

void pad_init(void)
{
    PAD1_CTRL = 0x40;
    PAD1_DADOS = 0x40;
}

u8 pad_ler(void)
{
    u8 a, b;
    PAD1_DADOS = 0x40;
    __asm__ volatile ("nop\n\tnop\n\tnop\n\tnop");
    a = PAD1_DADOS;                 /* 0 1 C B R L D U */
    PAD1_DADOS = 0x00;
    __asm__ volatile ("nop\n\tnop\n\tnop\n\tnop");
    b = PAD1_DADOS;                 /* 0 0 S A 0 0 D U */
    PAD1_DADOS = 0x40;
    return (u8)((~a & 0x3F) | ((~b & 0x30) << 2));
}

/* -- Z80 */
void z80_pedir_barramento(void)
{
    u16 t = 0;
    Z80_BUSREQ = 0x0100;
    while ((Z80_BUSREQ & 0x0100) && ++t < 20000) ;
}

void z80_liberar_barramento(void)
{
    Z80_BUSREQ = 0x0000;
}

void z80_reset(u8 segurar)
{
    Z80_RESET = segurar ? 0x0000 : 0x0100;
}

void z80_carregar(const u8 *prog, u16 tam)
{
    u16 i;
    z80_reset(0);
    z80_pedir_barramento();
    for (i = 0; i < tam; i++)
        Z80_RAM[i] = prog[i];
    z80_reset(1);
    z80_liberar_barramento();
}

void z80_seguro(void)
{
    static const u8 parar[] = {0xF3, 0x76};   /* di ; halt */
    z80_carregar(parar, sizeof(parar));
    z80_reset(0);
}

/* -- YM2612 */
#define YM_A0 REG8(0xA04000)

static void ym_esperar(void)
{
    u16 t = 0;
    while ((YM_A0 & 0x80) && ++t < 1000) ;
}

void ym_escrever(u8 parte, u8 reg, u8 val)
{
    volatile u8 *p = (volatile u8 *)(0xA04000 + (parte ? 2 : 0));
    ym_esperar();
    p[0] = reg;
    ym_esperar();
    p[1] = val;
}

/* -- PSG */
void psg_silenciar(void)
{
    PSG_PORTA = 0x9F;
    PSG_PORTA = 0xBF;
    PSG_PORTA = 0xDF;
    PSG_PORTA = 0xFF;
}

/* -- erro da CPU */
const char *volatile depuracao_etapa = "INICIO";

static const char *nome_vetor(u32 v)
{
    switch (v) {
    case 2:  return "BUS ERROR";
    case 3:  return "ADDRESS ERROR";
    case 4:  return "INSTRUCAO ILEGAL";
    case 5:  return "DIVISAO POR ZERO";
    case 8:  return "PRIVILEGIO";
    case 10: return "LINHA A";
    case 11: return "LINHA F";
    case 32: return "TRAP";
    default: return "OUTRA EXCECAO";
    }
}

void erro_cpu(u32 vetor, u16 *q)
{
    u8 grupo0 = vetor == 2 || vetor == 3;
    u32 pc, end = 0;
    u16 sr;
    if (grupo0) {
        /* 68000: funcao, endereco(2), instrucao, SR, PC(2) */
        end = ((u32)q[1] << 16) | q[2];
        sr = q[4];
        pc = ((u32)q[5] << 16) | q[6];
    } else {
        sr = q[0];
        pc = ((u32)q[1] << 16) | q[2];
    }
    vdp_reg(1, 0x44);
    vdp_reg(7, 0x00);
    vdp_cor(0, COR(4, 0, 0));
    vdp_cor(1, COR(7, 7, 7));
    vdp_zerar(CMD_VSRAM_ESCRITA, 1);
    texto_limpar_linhas(0, 28);
    texto(2, 3, 0, "ERRO DA CPU - TIRE UMA FOTO DESTA TELA");
    texto(2, 6, 0, "TIPO:");
    texto(9, 6, 0, nome_vetor(vetor));
    texto(2, 8, 0, "VETOR:");
    texto_dec(9, 8, 0, vetor, 2);
    texto(2, 10, 0, "PC:");
    texto_hex6(9, 10, 0, pc);
    texto(2, 12, 0, "SR:");
    texto_hex(9, 12, 0, sr, 4);
    if (grupo0) {
        texto(2, 14, 0, "ENDERECO:");
        texto_hex6(12, 14, 0, end);
    }
    texto(2, 17, 0, "ETAPA:");
    texto(9, 17, 0, depuracao_etapa ? depuracao_etapa : "?");
    for (;;) ;
}
