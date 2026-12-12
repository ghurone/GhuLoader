/* util.c - o gcc tambem gera chamadas a memcpy/memset sozinho */
#include "util.h"

void *memcpy(void *d, const void *s, unsigned long n)
{
    u8 *dd = (u8 *)d;
    const u8 *ss = (const u8 *)s;
    if ((((u32)dd | (u32)ss) & 1) == 0) {
        u32 *d4 = (u32 *)dd;
        const u32 *s4 = (const u32 *)ss;
        while (n >= 4) { *d4++ = *s4++; n -= 4; }
        dd = (u8 *)d4;
        ss = (const u8 *)s4;
    }
    while (n--) *dd++ = *ss++;
    return d;
}

/* de long em long quando o destino e par, como o memcpy */
void *memset(void *d, int c, unsigned long n)
{
    u8 *dd = (u8 *)d;
    if (!((u32)dd & 1)) {
        u32 v = (u8)c, *d4 = (u32 *)dd;
        v |= v << 8;
        v |= v << 16;
        while (n >= 4) { *d4++ = v; n -= 4; }
        dd = (u8 *)d4;
    }
    while (n--) *dd++ = (u8)c;
    return d;
}

int memcmp(const void *a, const void *b, unsigned long n)
{
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    for (; n; n--, x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}

u16 str_tam(const char *s)
{
    u16 n = 0;
    while (s[n]) n++;
    return n;
}

void str_copiar(char *d, const char *s, u16 max)
{
    u16 i = 0;
    if (!max) return;
    while (s[i] && i + 1 < max) { d[i] = s[i]; i++; }
    d[i] = 0;
}

void str_juntar(char *d, const char *s, u16 max)
{
    u16 n = str_tam(d);
    if (n < max) str_copiar(d + n, s, (u16)(max - n));
}

void str_juntar_num(char *d, u32 v, u16 max)
{
    char t[11];
    u8 k = 10;
    t[10] = 0;
    do { t[--k] = (char)('0' + v % 10); v /= 10; } while (v);
    str_juntar(d, t + k, max);
}

void caminho_juntar(char *d, const char *nome, u16 max)
{
    u16 n = str_tam(d);
    if (!n || d[n - 1] != '/') str_juntar(d, "/", max);
    str_juntar(d, nome, max);
}

char maiuscula(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

/* letra para comparar: maiuscula e, nos acentos do UTF-8 (C3 xx), a letra
 * base. Avanca o ponteiro. */
static u8 letra_base(const char **p)
{
    static const char latin1[64] =
        "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYPS"
        "AAAAAAACEEEEIIII" "DNOOOOO/OUUUUYPY";
    u8 c = (u8)*(*p)++;
    if (c == 0xC3 && **p) {
        u8 c2 = (u8)*(*p)++;
        if (c2 >= 0x80 && c2 <= 0xBF) return (u8)latin1[c2 - 0x80];
    }
    return (u8)maiuscula((char)c);
}

s16 str_comparar_sem_caixa(const char *a, const char *b)
{
    for (;;) {
        u8 x = *a ? letra_base(&a) : 0, y = *b ? letra_base(&b) : 0;
        if (x != y || !x) return (s16)(x - y);
    }
}

u8 str_comeca_com(const char *s, const char *inicio)
{
    for (; *inicio; s++, inicio++)
        if (maiuscula(*s) != maiuscula(*inicio)) return 0;
    return 1;
}

u8 str_termina_com(const char *s, const char *fim)
{
    u16 a = str_tam(s), b = str_tam(fim);
    return b <= a && str_igual_sem_caixa(s + a - b, fim);
}

u8 str_igual_sem_caixa(const char *a, const char *b)
{
    return str_comparar_sem_caixa(a, b) == 0;
}

u32 soma_words(const u16 *p, u32 n_words)
{
    u32 s = 0;
    while (n_words--) s += *p++;
    return s;
}

/* contador de 16 bits para o gcc usar dbra: ~3x mais rapido que somar words */
u32 soma_longs(const u32 *p, u32 bytes)
{
    u32 s = 0;
    u16 n = (u16)(bytes >> 2);
    while (n--) s += *p++;
    return s;
}
