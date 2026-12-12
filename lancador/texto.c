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

/* a cor nos 8 pixels de um long (sem multiplicar: o 68000 nao tem mulu de 32 bits) */
static u32 repetir(u8 cor)
{
    u32 v = cor & 15;
    v |= v << 4;
    v |= v << 8;
    return v | (v << 16);
}

/* Uma coluna de 8 px (letra ou retangulo), de cima para baixo, com passo
 * bytes entre as linhas de bits. A linha vira 16 bits ja no lugar: o byte
 * alto cai no bloco bx e o baixo no seguinte. O ponteiro desce um long por
 * linha e pula para a fileira de blocos de baixo a cada 8. */
static void coluna(Faixa *f, s16 x, s16 y, const u8 *b, u8 passo, u8 alt, u32 cor)
{
    u16 bx = (u16)(x >> 3), alt_px = (u16)(f->alt * 8), pula = (u16)(f->larg * 8 - 7);
    u8 sh = (u8)(8 - (x & 7)), dois = (x & 7) && bx + 1 < f->larg;
    u32 *l;
    if (x < 0 || bx >= f->larg) return;
    while (y < 0 && alt) {
        y++;
        alt--;
        b += passo;
    }
    l = f->px + ((u16)(y >> 3) * f->larg + bx) * 8 + (y & 7);
    for (; alt && (u16)y < alt_px; alt--, b += passo) {
        if (*b) {
            u16 w = (u16)(*b << sh);
            u32 m = expande[w >> 8];
            *l = (*l & ~m) | (m & cor);
            if (dois && (u8)w) {
                m = expande[(u8)w];
                l[8] = (l[8] & ~m) | (m & cor);
            }
        }
        l += (++y & 7) ? 1 : pula;
    }
}

/* dois pixels por byte, o par no nibble alto: sem deslocamento de 32 bits */
void faixa_ponto(Faixa *f, s16 x, s16 y, u8 cor)
{
    u8 *b;
    if (x < 0 || y < 0 || x >= f->larg * 8 || y >= f->alt * 8) return;
    b = (u8 *)(f->px + ((u16)(y >> 3) * f->larg + (x >> 3)) * 8 + (y & 7)) + ((x & 7) >> 1);
    *b = (x & 1) ? (u8)((*b & 0xF0) | cor) : (u8)((*b & 0x0F) | (cor << 4));
}

/* um bloco (8 longs) por volta */
void faixa_limpar(Faixa *f, u8 cor)
{
    u32 v = repetir(cor);
    u16 n = (u16)f->larg * f->alt;
    u32 *p = f->px;
    while (n--) {
        p[0] = v; p[1] = v; p[2] = v; p[3] = v;
        p[4] = v; p[5] = v; p[6] = v; p[7] = v;
        p += 8;
    }
}

/* de 8 em 8 px de largura, a mesma linha de bits em todas as linhas (passo 0) */
void faixa_ret(Faixa *f, s16 x, s16 y, s16 w, s16 h, u8 cor)
{
    u32 v = repetir(cor);
    if (h > 255) h = 255;
    while (w > 0 && h > 0) {
        u8 n = (u8)(w > 8 ? 8 : w), bits = (u8)(0xFF00 >> n);
        coluna(f, x, y, &bits, 0, (u8)h, v);
        x += n;
        w -= n;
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

static s16 desenhar_car(Faixa *f, s16 x, s16 y, u8 c, const Fonte *fn, u32 cor)
{
    const u8 *b = fn->bits + fn->ini[c];
    coluna(f, x, y, b, fn->bytes_linha, fn->alt, cor);
    if (fn->bytes_linha == 2) coluna(f, (s16)(x + 8), y, b + 1, 2, fn->alt, cor);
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
    u32 v = repetir(cor);
    while (*s) {
        u8 c = existe(fn, proximo(&s));
        if (reserva && x + fn->larg[c] > fim - reserva) {
            return faixa_texto(f, x, y, RETICENCIAS, fn, cor, 0);
        }
        x = desenhar_car(f, x, y, c, fn, v);
    }
    return x;
}

/* um bloco (8 longs) por volta */
void faixa_enviar(const Faixa *f)
{
    u16 n = (u16)f->larg * f->alt;
    const u32 *p = f->px;
    vdp_vram_endereco((u16)(f->vram * 32));
    while (n--) {
        VDP_DATA32 = p[0]; VDP_DATA32 = p[1]; VDP_DATA32 = p[2]; VDP_DATA32 = p[3];
        VDP_DATA32 = p[4]; VDP_DATA32 = p[5]; VDP_DATA32 = p[6]; VDP_DATA32 = p[7];
        p += 8;
    }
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
