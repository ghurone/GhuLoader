/* texto.h - texto proporcional (fonte Fita) desenhado em faixas de blocos.
 * O VDP so mostra blocos 8x8; a faixa e um retangulo de blocos na RAM onde
 * o texto e desenhado pixel a pixel, depois enviado para a VRAM. */
#ifndef TEXTO_H
#define TEXTO_H

#include "tipos.h"

typedef struct {
    const u8  *larg;       /* largura de cada caractere (Latin-1) */
    const u16 *ini;        /* inicio em bits; $FFFF = nao existe */
    const u8  *bits;
    u8 alt;                /* linhas */
    u8 bytes_linha;        /* 1 (ate 8 px) ou 2 (ate 16 px) */
} Fonte;

extern const Fonte fonte_texto, fonte_titulo, fonte_fina;

typedef struct {
    u32 *px;               /* 8 longs (4 bits por pixel) por bloco */
    u8   larg, alt;        /* em blocos */
    u16  vram;             /* primeiro bloco na VRAM */
} Faixa;

void texto_iniciar(void);                    /* uma vez, antes de desenhar */
void faixa_limpar(Faixa *f, u8 cor);
void faixa_ret(Faixa *f, s16 x, s16 y, s16 w, s16 h, u8 cor);
void faixa_ponto(Faixa *f, s16 x, s16 y, u8 cor);
/* limite > 0: corta com "..." se passar da largura. Devolve o x final. */
s16  faixa_texto(Faixa *f, s16 x, s16 y, const char *s, const Fonte *fonte, u8 cor, s16 limite);
s16  texto_largura(const char *s, const Fonte *fonte);
void faixa_enviar(const Faixa *f);
/* aponta celulas do plano (col, lin) para os blocos da faixa */
void faixa_mapa(const Faixa *f, u16 plano, u8 col, u8 lin, u8 paleta);

#endif
