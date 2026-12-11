/* bandeiras.h - bandeira de onde o jogo saiu, no cabecalho */
#ifndef BANDEIRAS_H
#define BANDEIRAS_H

#include "tipos.h"
#include "texto.h"

enum {
    B_BRASIL, B_EUA, B_EUROPA, B_JAPAO, B_COREIA, B_CHINA, B_MUNDO, B_ESPANHA,
    B_FRANCA, B_ALEMANHA, B_ITALIA, B_SUECIA, B_HOLANDA, B_REINO_UNIDO, N_BANDEIRAS
};

#define BANDEIRA_LARG 13
#define BANDEIRA_ALT  9

/* ate max bandeiras, pelo nome do arquivo ou pelo cabecalho ($1F0) */
u8   bandeiras_do_jogo(const char *arquivo, const u8 *cabecalho, u8 *lista, u8 max);
void bandeira_desenhar(Faixa *f, s16 x, s16 y, u8 bandeira);

#endif
