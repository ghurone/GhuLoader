/* jogo.h - leva uma ROM do cartao para a SDRAM e entrega o console a ela.
 * Mesma receita do MDI da Tectoy: o jogo fica na SDRAM depois do menu,
 * a copia usa a janela $400000 (JUMP_CTRL = $10) e o salto usa
 * JUMP_CTRL = 9 com 68K_END apontando para o jogo. */
#ifndef JOGO_H
#define JOGO_H

#include "tipos.h"
#include "fat.h"

/* medidos no console (12/2026) */
#define CLK_M68K_FIEL 0x0503   /* 7,67 MHz, 100% */
#define CLK_Z80_FIEL  0x0507   /* 3,59 MHz, 100,3% */
#define PSG_FIEL      0x0078   /* La 440 */
/* FM: o byte alto divide o clock do som ($26, o mais perto do La); o baixo e
 * o clock dos timers do YM. O RK2500 conta um tique a mais por volta do timer,
 * e $1F compensa isso no ritmo das musicas (timer B): docs/clocks-e-som.md */
#define FM_FIEL       0x261F

#define JOGO_OK            0
#define JOGO_ERRO_ABRIR    1
#define JOGO_ERRO_LEITURA  2
#define JOGO_ERRO_GRANDE   3
#define JOGO_ERRO_VERIFICA 4

typedef struct {
    u32 end_menu;       /* este programa na SDRAM (68K_END no boot) */
    u32 end_jogo;       /* onde o jogo e carregado */
    u32 tam_jogo;
    u32 soma;           /* soma das longs da imagem, com os ajustes */
    u8  cabecalho[512];
} JogoInfo;

extern JogoInfo jogo;
extern char jogo_caminho[200];

/* copia do menu na SDRAM para consertar o que a gravacao no cartao estraga
 * (sd_proteger_programa), longe do jogo */
#define JOGO_COPIA_MENU 0x700000UL

/* 8 KB livres fora de jogo_carregar / jogo_conferir_imagem */
#define JOGO_BLOCO_BYTES 8192
extern u16 jogo_bloco[JOGO_BLOCO_BYTES / 2];

/* registradores do SoC gravados logo antes do salto, depois dos valores
 * fieis (opcoes e FM do jogo). Vao no bilhete: valem na volta do Reset. */
#define JOGO_MAX_EXTRAS 12
typedef struct { u16 off; u16 valor; } JogoExtra;   /* registrador $B00000 + off */
extern JogoExtra jogo_extras[JOGO_MAX_EXTRAS];
extern u16 jogo_n_extras;

void jogo_preparar(void);                 /* chamar no inicio */
u8   jogo_carregar(const char *caminho, void (*progresso)(u32 feito, u32 total));
u8   jogo_eh_smd(const char *caminho, u32 tam);
/* os 512 bytes do cabecalho da ROM, tambem de .SMD (intercalado). 0 = ok.
 * O arquivo (fat_arq_de) precisa de JOGO_CAB_BYTES: no .SMD o cabecalho
 * fica dentro do primeiro bloco */
#define JOGO_CAB_BYTES(smd) ((smd) ? 0x4200UL : 512UL)
u8   jogo_ler_cabecalho_de(FatArq *a, u8 smd, u8 *cabecalho);
void jogo_iniciar(void);                  /* nao volta */

/* le/troca uma word da imagem pelo endereco do 68K, mantendo a soma */
u16  jogo_ler_word(u32 end68k);
void jogo_escrever_word(u32 end68k, u16 v);

/* "Bilhete" para o Reset voltar ao jogo: fica em end_menu + $1FE00, depois
 * do fim do MDI.BIN, e o firmware nao apaga a SDRAM no Reset. */
#define JOGO_BILHETE_OFF 0x1FE00UL
void jogo_marcar(const char *caminho);
void jogo_esquecer(void);
u8   jogo_retorno(void);                  /* 1 = o jogo do bilhete continua na SDRAM */
/* 0 = imagem igual a da carga. O jogo consegue escrever word na propria
 * "ROM", entao pode ter se alterado. */
u8   jogo_conferir_imagem(void (*progresso)(u32 feito, u32 total));

/* acesso pela janela. Pode ser chamada da ROM; src pode estar na ROM. */
void sdram_escrever(u32 end, const void *src, u32 bytes);   /* bytes par */
void sdram_ler(u32 end, void *dst, u32 bytes);              /* dst na RAM */
void escrever_ram(u32 end, const u16 *src, u32 bytes);     /* NA_RAM, src na RAM */

#endif
