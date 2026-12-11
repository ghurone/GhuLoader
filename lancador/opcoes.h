/* opcoes.h - opcoes por jogo (botao C), guardadas no RKSAVES.BIN */
#ifndef OPCOES_H
#define OPCOES_H

#include "tipos.h"

#define OP_REGIAO     0x03      /* 0 automatica, 1 Japao, 2 Americas, 3 Europa */
#define OP_RAPIDA     0x04      /* de antes: 68K a $0003. Hoje e o OP_M68K */
#define OP_SEM_SAVE   0x08
/* avancado: 0 = padrao. 68K e Z80 guardam o byte alto do clock + 1
 * ($0n03 e $0n07; no Z80, 11 e o $0008); YM, o byte baixo do $B01054
 * (clock dos timers) */
#define OP_M68K       0x000000F0UL
#define OP_Z80        0x00000F00UL
#define OP_YM         0x0003F000UL
#define OP_AVANCADO   (OP_RAPIDA | OP_M68K | OP_Z80 | OP_YM)

/* tela de opcoes; 1 = o usuario apertou A (jogar), 0 = voltou com B.
 * Os cheats da ROM ja devem estar carregados (cheats_carregar). */
u8   opcoes_tela(const char *nome, const u8 *cabecalho);
u32  opcoes_do_jogo(const u8 *cabecalho);
/* registradores da regiao e da velocidade em jogo_extras */
void opcoes_aplicar(u32 opcoes, const u8 *cabecalho);

#endif
