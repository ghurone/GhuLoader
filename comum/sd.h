/* sd.h - cartao SD pelo controlador do RedKid 2500 (ver docs/cartao-sd.md) */
#ifndef SD_H
#define SD_H

#include "tipos.h"

#define SD_OK            0
#define SD_ERRO_CMD0     1
#define SD_ERRO_ACMD41   2
#define SD_ERRO_CMD2     3
#define SD_ERRO_CMD3     4
#define SD_ERRO_CMD7     5
#define SD_ERRO_4BITS    6
#define SD_ERRO_LEITURA  7
#define SD_ERRO_ESCRITA  8

typedef struct {
    u8  alta_cap;     /* SDHC/SDXC: endereco em setores */
    u8  quatro_bits;
    u16 rca;
    u32 ocr;
    u8  ultimo_cmd;   /* diagnostico */
    u16 ultimo_flag;  /* $B00244 no ultimo erro (status do cartao nos passos 1 e 4) */
    u8  passo;        /* escrita: 1 tran, 2 CMD24, 3 dados, 4 tran depois, 5 ocupado */
} SdInfo;

extern SdInfo sd_info;

u8 sd_iniciar(void);
u8 sd_ler(u32 lba, u16 n, void *buf);
/* so em setores de um arquivo que ja existe (ver save.c) */
u8 sd_escrever(u32 lba, u16 n, const void *buf);

/* Depois de gravar, o cartao so atende de novo depois de reiniciado
 * (12/2026). sd_escrever_lista grava um setor por sessao, reiniciando
 * entre eles; depois de gravar, chamar sd_voltar antes do proximo acesso. */
u8 sd_voltar(void);
extern u16 sd_folga;      /* quadros parados depois de cada setor gravado */
extern u8  sd_descarte;   /* comando que espera dar timeout depois de gravar */
u8 sd_escrever_lista(const u32 *lba, const u16 *const *buf, u16 n);

/* Rastro na tela: 1 tran antes, 2 CMD24, 3 dados, 4 tran depois,
 * 5 ocupado, 0 terminou; A leitura, B inicializacao. */
extern u8 sd_rastro_linha;

/* diario de eventos na tela e conferencia da ROM depois de gravar (teste
 * de gravacao). sd_rom_sdram = programa na SDRAM, sd_rom_copia = copia
 * boa dele, para consertar blocos estragados. */
extern u8  sd_diario;
extern u32 sd_rom_sdram, sd_rom_copia;

/* Gravar no cartao estraga parte do programa na SDRAM. Com a copia feita
 * aqui, cada sessao de gravacao confere o programa e conserta os blocos
 * estragados antes de voltar para ele. Chamar antes de gravar. */
void sd_proteger_programa(u32 end_programa, u32 end_copia);
extern u16 sd_consertados;

/* o que a gravacao estragou no programa (para o diagnostico): bloco de
 * 1 KB, primeira word diferente, quantas, e 8 words a partir dela */
#define SD_MAX_ESTRAGOS 6
typedef struct {
    u16 bloco, pos, n;
    u16 ruim[8], bom[8];
} SdEstrago;
extern SdEstrago sd_estragos[SD_MAX_ESTRAGOS];
extern u8 sd_n_estragos;
#define SD_N_REGS 24
void sd_ler_regs(u16 *dst);
void sd_marco(u8 codigo, u16 valor);
void sd_marcar_regs(void);   /* 0 = sem rastro; senao, linha onde aparece "passo valor" */

/* as interrupcoes ficam desligadas no SD; quem quiser contar quadros
 * durante leituras longas usa este contador */
extern volatile u16 sd_quadros;
void sd_poll_quadro(void);

#endif
