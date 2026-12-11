/* save.h - SRAM dos jogos no cartao.
 * O FAT nao cria arquivos, entao tudo fica num arquivo feito no PC
 * (configurador/cartao.py) e so os setores dele sao reescritos. O arquivo
 * e uma fila de blocos iguais (o configurador acrescenta mais no fim):
 *   setores 0-31  diretorio, 256 entradas de 64 bytes, uma por jogo
 *   depois        256 slots de 32 KB, na ordem das entradas
 * A SRAM do jogo e a faixa end_jogo + inicio da SDRAM, guardada como esta. */
#ifndef SAVE_H
#define SAVE_H

#include "tipos.h"

#define SAVE_ARQUIVO "/TECTOY/SAVE/RKSAVES.BIN"

#define SAVE_OK          0
#define SAVE_SEM_SRAM    1
#define SAVE_SEM_ARQUIVO 2
#define SAVE_CHEIO       3
#define SAVE_ERRO_SD     4
#define SAVE_GRANDE      5   /* maior que um slot (32 KB) */

/* faixa da SRAM no cabecalho ($1B0 "RA", $1B4 inicio, $1B8 fim), sempre
 * dentro de $200000-$3FFFFF, a mesma faixa que linha_a.s trata */
u8 save_info(const u8 *cabecalho, u32 *inicio, u32 *tam);

/* onde a SRAM esta na SDRAM, a partir de end_jogo + inicio: 0, ou outro
 * lugar quando a ROM ocupa a faixa (jogo de mais de 2 MB, ver patches.h) */
extern u32 save_desvio_sram;

/* depois da carga: poe o save na SDRAM, ou $FF se o jogo ainda nao tem */
u8 save_restaurar(void);
/* depois do Reset: grava no cartao se mudou (*gravou = 1). Antes,
 * sd_proteger_programa; depois, sd_voltar antes de ler o cartao (ver sd.h). */
u8 save_gravar(u8 *gravou);

/* opcoes do jogo no lancador, na mesma entrada do save (0 = padrao).
 * Gravar segue as mesmas regras do save_gravar. */
u8 save_opcoes_ler(const u8 *cabecalho, u32 *opcoes);
u8 save_opcoes_gravar(const u8 *cabecalho, u32 opcoes);

/* setores do fim do RKSAVES.BIN, so usados quando os 256 slots enchem:
 * o teste de gravacao escreve neles. 0 = erro */
u32 save_lba_reserva(u16 i);

#endif
