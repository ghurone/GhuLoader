/* patches.h - patches de save na imagem da SDRAM, antes do salto.
 * As escritas de byte na SRAM (que o RK2500 ignora) viram codigos $Axxx
 * tratados por linha_a.s; a lista vem do PC (.PAT). */
#ifndef PATCHES_H
#define PATCHES_H

#include "tipos.h"

/* onde residente.s (linha_a.s + vigia) fica no espaco do jogo (SDRAM, aceita
 * word e execucao), e a tabela de descritores do linha_a.s */
#define RESIDENTE_INI  0x4E0000UL  /* RAM do jogo guardada, residente, tabela: o jogo tem que acabar antes */
#define LINHA_A_END    0x4F0000UL
#define LINHA_A_TABELA 0x4F2000UL
#define OP_DMA_W       17          /* linha_a.s: disparo de DMA (move.w, move.l) */
#define OP_DMA_L       18
#define OP_SRAM_W      19          /* move/clr de word ou long na SRAM */
#define OP_SRAM_L      20

/* Jogo de mais de 2 MB com SRAM: a ROM ocupa $200000 e o $A130F1 troca as
 * duas. Fora do lugar, a SRAM fica guardada aqui (residente.s). */
#define BANCO_GUARDA   0x4F8000UL
#define BANCO_DESVIO   (BANCO_GUARDA - 0x200000UL)
extern u32 patches_banco_fim;     /* fim da faixa trocada; 0 = jogo comum */

/* Jogo que salva num EEPROM serial (I2C): o linha_a.s imita o chip. O estado
 * e a memoria dele ficam no espaco do jogo; o .PAT (versao 3) traz os pinos
 * e o tipo do chip. */
#define EE_EST         0x4F1800UL
#define EE_DADOS       0x4F4000UL
#define EE_LIGADO      0x4545     /* em "ativo": a SDRAM guarda sobras do jogo anterior */
typedef struct {
    u16 ativo, scl_bit, sda_bit, out_bit, so_impar, adr_bits, mascara, pagina;
    u16 sda, scl, sda_ant, scl_ant, ciclos, rw;
    u32 dev;
    u16 palavra, buffer, estado;
    u32 leitura;
    u16 escritas, gravados;       /* contadores, para depurar */
} EepromEstado;                   /* offsets em linha_a.s */
/* tamanho da memoria do EEPROM do jogo carregado; 0 = o jogo nao usa */
u32 patches_eeprom_tam(void);

/* aplica o .PAT do jogo carregado: escritas trocadas (0 = sem patch ou sem
 * arquivo), -1 = o .PAT e de outra ROM (nada e alterado) */
s16 patches_aplicar(const char *caminho_pat, u8 com_save);

/* copia o residente.s para o jogo (sem mexer em vetores) */
void residente_instalar(void);

/* no Reset, antes de voltar ao jogo: confere o residente e regrava se mudou */
#define PATCH_INTACTO     1
#define PATCH_REFEITO     2
u8 patches_reinstalar(void);

#endif
