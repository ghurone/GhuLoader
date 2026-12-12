/* capa.h - imagem do jogo ao lado da lista (arquivo .CAP de
 * configurador/cap.py), nas paletas 1 a 3 */
#ifndef CAPA_H
#define CAPA_H

#include "tipos.h"
#include "fat.h"

/* arquivo do PC para uma ROM: <pasta><pasta dentro de ROM>/<nome sem extensao><ext> */
void caminho_do_jogo(char *dst, u16 max, const char *rom, const char *pasta, const char *ext);
/* /TECTOY/CAPAS/<pasta dentro de ROM>: cada capa tem o nome da ROM com .CAP */
void capa_pasta(char *dst, u16 max, const char *pasta_rom);
u8   capa_carregar_de(FatArq *a);               /* 0 = mostrou; arquivo ja achado (fat_arq_de) */
void capa_mostrar(const u8 *dados);
void capa_vazia(const char *nome);              /* caixa neutra com o nome */

#endif
