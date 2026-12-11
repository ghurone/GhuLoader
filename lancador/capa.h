/* capa.h - imagem do jogo ao lado da lista (arquivo .CAP de
 * configurador/cap.py), nas paletas 1 a 3 */
#ifndef CAPA_H
#define CAPA_H

#include "tipos.h"

/* arquivo do PC para uma ROM: <pasta><pasta dentro de ROM>/<nome sem extensao><ext> */
void caminho_do_jogo(char *dst, u16 max, const char *rom, const char *pasta, const char *ext);
/* /TECTOY/CAPAS/<pasta dentro de ROM>/<nome sem extensao>.CAP */
void capa_caminho(char *dst, u16 max, const char *caminho_rom);
u8   capa_carregar(const char *caminho_cap);    /* 0 = mostrou */
void capa_mostrar(const u8 *dados);
void capa_vazia(const char *nome);              /* caixa neutra com o nome */
void capa_do_jogo(const char *rom, const char *nome);   /* capa ou, sem ela, o nome */

#endif
