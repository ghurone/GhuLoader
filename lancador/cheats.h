/* cheats.h - cheats do jogo (/TECTOY/CHEATS/..., de configurador/cheats_cartao.py) */
#ifndef CHEATS_H
#define CHEATS_H

#include "tipos.h"

u16  cheats_carregar(const char *caminho_rom);   /* quantos cheats tem a lista */
u16  cheats_total(void);
u16  cheats_ligados(void);
void cheats_tela(const char *nome);             /* liga e desliga; grava se mudou */

/* Depois da carga: troca as words da ROM e passa os de RAM ao vigia.
 * 1 = tem cheat de RAM (precisa do gancho no vblank). */
u8   cheats_aplicar(void);

#endif
