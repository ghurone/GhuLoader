/* fat.h - FAT16/FAT32 com nomes longos. Nao cria nem aumenta arquivos. */
#ifndef FAT_H
#define FAT_H

#include "tipos.h"

/* nome longo em UTF-8 com o 0 do fim; os nomes do No-Intro chegam a 92 bytes */
#define FAT_NOME_MAX  128
#define FAT_ATR_PASTA 0x10

#define FAT_OK           0
#define FAT_ERRO_SD      1
#define FAT_ERRO_FORMATO 2
#define FAT_NAO_ACHOU    3

typedef struct {
    char nome[FAT_NOME_MAX];   /* nome longo (ou 8.3) em ASCII */
    u8   atr;
    u32  tam;
    u32  cluster;
} FatEntrada;

typedef struct {
    u32 cluster;       /* 0 = raiz fixa do FAT16 */
    u32 setor;         /* LBA atual */
    u16 indice;        /* entrada dentro do setor */
    u16 setor_no_clus;
    u8  fim;
} FatDir;

typedef struct {
    u32 cluster_ini;
    u32 cluster;       /* cluster que contem "pos" */
    u32 tam;
    u32 pos;
} FatArq;

typedef struct {
    u8  tipo;           /* 16 ou 32 */
    u32 lba_part;
    u8  setores_clus;
    u32 lba_fat;
    u32 lba_raiz;       /* FAT16 */
    u16 setores_raiz;
    u32 lba_dados;
    u32 cluster_raiz;   /* FAT32 */
    u32 clusters;
} FatVolume;

extern FatVolume fat_vol;

u8  fat_montar(void);
u8  fat_dir_abrir(FatDir *d, const char *caminho);
u8  fat_dir_ler(FatDir *d, FatEntrada *e);            /* 1 = leu, 0 = fim */
u8  fat_achar(const char *caminho, FatEntrada *e);
u8  fat_arq_abrir(FatArq *a, const char *caminho);
void fat_arq_de(FatArq *a, u32 cluster, u32 tam);     /* arquivo ja achado numa pasta */
u32 fat_arq_ler(FatArq *a, void *buf, u32 n);         /* bytes lidos */
/* setores inteiros direto para buf, juntando clusters vizinhos numa leitura
 * so. pos tem que ser multiplo de 512. Devolve setores lidos. */
u16 fat_arq_ler_setores(FatArq *a, void *buf, u16 n);
/* LBA de um setor do arquivo (0 = fora dele). Rapido em ordem crescente. */
u32 fat_arq_lba(const FatArq *a, u32 setor);

#endif
