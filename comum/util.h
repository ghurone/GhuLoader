/* util.h - memoria, texto e leitura de campos (sem libc) */
#ifndef UTIL_H
#define UTIL_H

#include "tipos.h"

void *memcpy(void *d, const void *s, unsigned long n);
void *memset(void *d, int c, unsigned long n);
int   memcmp(const void *a, const void *b, unsigned long n);

u16   str_tam(const char *s);
void  str_copiar(char *d, const char *s, u16 max);   /* sempre termina com 0 */
void  str_juntar(char *d, const char *s, u16 max);
void  str_juntar_num(char *d, u32 v, u16 max);          /* em decimal */
void  caminho_juntar(char *d, const char *nome, u16 max);   /* poe a "/" se faltar */
char  maiuscula(char c);
u8    str_igual_sem_caixa(const char *a, const char *b);
s16   str_comparar_sem_caixa(const char *a, const char *b);
u8    str_comeca_com(const char *s, const char *inicio);   /* sem caixa */
u8    str_termina_com(const char *s, const char *fim);     /* sem caixa */

u32   soma_words(const u16 *p, u32 n_words);
u32   soma_longs(const u32 *p, u32 bytes);    /* bytes multiplo de 4, ate 256 KB */

static inline u32 min_u32(u32 a, u32 b) { return a < b ? a : b; }

/* campos little-endian (FAT) e big-endian (cabecalho da ROM) */
static inline u16 le16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static inline u32 le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static inline u16 le16_be(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static inline u32 le32_be(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

#endif
