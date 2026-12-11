/* vigia.h - save durante o jogo (comum/residente.s chama o lancador) */
#ifndef VIGIA_H
#define VIGIA_H

#include "tipos.h"

/* Copia o residente.s para o jogo e poe o gancho no vblank. 0 = o gancho
 * ja estava la sem o vetor original (carregar o jogo de novo). */
u8 vigia_ligar(void);

/* cheats de RAM reescritos a cada quadro; valem no proximo vigia_ligar */
#define VIGIA_MAX_CODIGOS 32
typedef struct {
    u32 end;
    u16 valor;
    u16 byte;            /* 0 = word */
} VigiaCodigo;
void vigia_codigos(const VigiaCodigo *c, u16 n);

/* jogo que salva com escrita de word: o vigia soma a SRAM [ini, fim) */
void vigia_somar_sram(u32 ini, u32 fim);
/* jogo de mais de 2 MB: faixa $200000-fim trocada pelo $A130F1 */
void vigia_banco(u32 fim);
void vigia_onde_sram(void);           /* acerta save_desvio_sram */
void vigia_banco_desfazer(void);      /* no Reset: ROM de volta ao lugar */

u8 vigia_no_jogo(void);    /* o vblank do jogo passa pelo vigia */
u8 vigia_pendente(void);   /* o jogo escreveu na SRAM e o vigia ainda nao gravou */

#endif
