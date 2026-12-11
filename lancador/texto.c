/* texto.c - fonte Fita em faixas de blocos */
#include "texto.h"
#include "md.h"

#define RETICENCIAS "\xC2\x85"   /* U+0085: glifo proprio, pontos separados */

/* bits de uma linha (8 px) -> mascara de 8 pixels de 4 bits ($F por bit) */
static u32 expande[256];

void texto_iniciar(void)
{
    u16 b;
    u8 i;
    for (b = 0; b < 256; b++) {
        u32 m = 0;
        for (i = 0; i < 8; i++)
            if (b & (0x80 >> i)) m |= 0xFUL << ((7 - i) * 4);
        expande[b] = m;
    }
}

/* 8 pixels de uma vez: o grupo pode cair em dois blocos vizinhos */
static void linha8(Faixa *f, s16 x, s16 y, u8 bits, u8 cor)
{
    u32 m, v, *l;
    u16 bx;
    u8 sh;
    if (!bits || x < 0 || y < 0 || y >= f->alt * 8) return;
    m = expande[bits];
    v = m & (cor * 0x11111111UL);
    bx = (u16)(x >> 3);
    sh = (u8)((x & 7) * 4);
    l = f->px + ((u16)(y >> 3) * f->larg + bx) * 8 + (y & 7);
    if (bx < f->larg) *l = (*l & ~(m >> sh)) | (v >> sh);
    if (sh && bx + 1 < f->larg) {
        l += 8;
        *l = (*l & ~(m << (32 - sh))) | (v << (32 - sh));
    }
}

void faixa_ponto(Faixa *f, s16 x, s16 y, u8 cor)
{
    u32 *l;
    u8 sh;
    if (x < 0 || y < 0 || x >= f->larg * 8 || y >= f->alt * 8) return;
    l = f->px + ((u16)(y >> 3) * f->larg + (x >> 3)) * 8 + (y & 7);
    sh = (u8)((7 - (x & 7)) * 4);
    *l = (*l & ~(0xFUL << sh)) | ((u32)cor << sh);
}

void faixa_limpar(Faixa *f, u8 cor)
{
    u32 v = cor * 0x11111111UL;
    u16 n = (u16)f->larg * f->alt * 8;
    u32 *p = f->px;
    while (n--) *p++ = v;
}

void faixa_ret(Faixa *f, s16 x, s16 y, s16 w, s16 h, u8 cor)
{
    s16 j;
    for (j = 0; j < h; j++) {
        s16 xx = x, resto = w;
        while (resto > 0) {
            u8 n = (u8)(resto > 8 ? 8 : resto);
            linha8(f, xx, y + j, (u8)(0xFF00 >> n), cor);
            xx += n;
            resto -= n;
        }
    }
}

/* UTF-8 (so ate U+00FF) -> Latin-1 */
static u8 proximo(const char **s)
{
    u8 c = (u8)*(*s)++;
    if ((c & 0xE0) == 0xC0 && **s) {
        u8 c2 = (u8)*(*s)++;
        return (u8)(((c & 0x03) << 6) | (c2 & 0x3F));
    }
    return c;
}

static u8 existe(const Fonte *fn, u8 c)
{
    return fn->ini[c] != 0xFFFF ? c : '?';
}

static s16 desenhar_car(Faixa *f, s16 x, s16 y, u8 c, const Fonte *fn, u8 cor)
{
    const u8 *b = fn->bits + fn->ini[c];
    u8 ly;
    for (ly = 0; ly < fn->alt; ly++, b += fn->bytes_linha) {
        linha8(f, x, y + ly, b[0], cor);
        if (fn->bytes_linha == 2) linha8(f, x + 8, y + ly, b[1], cor);
    }
    return (s16)(x + fn->larg[c] + 1);
}

s16 texto_largura(const char *s, const Fonte *fn)
{
    s16 w = 0;
    while (*s) w += fn->larg[existe(fn, proximo(&s))] + 1;
    return w ? w - 1 : 0;
}

s16 faixa_texto(Faixa *f, s16 x, s16 y, const char *s, const Fonte *fn, u8 cor, s16 limite)
{
    s16 fim = limite > 0 ? x + limite : 0x7FFF;
    s16 reserva = limite > 0 && texto_largura(s, fn) > limite ? texto_largura(RETICENCIAS, fn) + 1 : 0;
    while (*s) {
        u8 c = existe(fn, proximo(&s));
        if (reserva && x + fn->larg[c] > fim - reserva) {
            return faixa_texto(f, x, y, RETICENCIAS, fn, cor, 0);
        }
        x = desenhar_car(f, x, y, c, fn, cor);
    }
    return x;
}

void faixa_enviar(const Faixa *f)
{
    u16 n = (u16)f->larg * f->alt * 16;
    const u16 *p = (const u16 *)f->px;
    vdp_vram_endereco((u16)(f->vram * 32));
    while (n--) VDP_DATA16 = *p++;
}

void faixa_mapa(const Faixa *f, u16 plano, u8 col, u8 lin, u8 paleta)
{
    u8 i, j;
    u16 bloco = f->vram;
    for (j = 0; j < f->alt; j++) {
        vdp_vram_endereco((u16)(plano + ((lin + j) * PLANO_LARG + col) * 2));
        for (i = 0; i < f->larg; i++)
            VDP_DATA16 = (u16)((paleta << 13) | bloco++);
    }
}
