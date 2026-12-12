/* fat.c - FAT16/FAT32 com nomes longos */
#include "fat.h"
#include "sd.h"
#include "util.h"

#define FIM_CADEIA 0xFFFFFFFFUL
#define NENHUM     0xFFFFFFFFUL

FatVolume fat_vol;

/* um setor de cache para dados/diretorios e outro para a FAT */
typedef struct { u32 lba; u16 buf[256]; } Cache;
static Cache cache_dados = {NENHUM, {0}};
static Cache cache_fat   = {NENHUM, {0}};

/* as ultimas pastas abertas: sem isso, cada arquivo refaz o caminho desde a
 * raiz (a capa, o cabecalho e os cheats de cada jogo ficam em pastas fixas) */
#define PASTAS_GUARDADAS 4
static struct { char caminho[128]; u32 cluster; } pastas[PASTAS_GUARDADAS];
static u8 pasta_prox;

/* cursor de fat_arq_lba: ultimo cluster achado na cadeia */
static struct { u32 ini, indice, cluster; } cursor;

static const u8 *ler_cache(Cache *c, u32 lba)
{
    if (lba != c->lba) {
        if (sd_ler(lba, 1, c->buf)) {
            c->lba = NENHUM;
            return NULL;
        }
        c->lba = lba;
    }
    return (const u8 *)c->buf;
}

static u32 prox_cluster(u32 c)
{
    const u8 *p;
    u32 off, v;
    if (fat_vol.tipo == 32) {
        off = c * 4;
        p = ler_cache(&cache_fat, fat_vol.lba_fat + (off >> 9));
        if (!p) return FIM_CADEIA;
        v = le32(p + (off & 511)) & 0x0FFFFFFFUL;
        return (v >= 0x0FFFFFF8UL || v < 2) ? FIM_CADEIA : v;
    }
    off = c * 2;
    p = ler_cache(&cache_fat, fat_vol.lba_fat + (off >> 9));
    if (!p) return FIM_CADEIA;
    v = le16(p + (off & 511));
    return (v >= 0xFFF8 || v < 2) ? FIM_CADEIA : v;
}

static u32 cluster_lba(u32 c)
{
    return fat_vol.lba_dados + (c - 2) * fat_vol.setores_clus;
}

static u32 bytes_cluster(void)
{
    return (u32)fat_vol.setores_clus << 9;
}

/* -- montagem */
static u8 particao_fat(u8 t)
{
    return t == 0x01 || t == 0x04 || t == 0x06 || t == 0x0B || t == 0x0C || t == 0x0E;
}

u8 fat_montar(void)
{
    const u8 *b;
    u32 part = 0, tot, fatsz, sistema;
    u16 res, nraiz;
    u8 nfats;

    cache_dados.lba = cache_fat.lba = NENHUM;
    cursor.ini = 0;
    memset(pastas, 0, sizeof(pastas));
    b = ler_cache(&cache_dados, 0);
    if (!b) return FAT_ERRO_SD;
    if (b[510] != 0x55 || b[511] != 0xAA) return FAT_ERRO_FORMATO;
    if (particao_fat(b[0x1C2]) && le32(b + 0x1C6) != 0) {   /* MBR */
        part = le32(b + 0x1C6);
        b = ler_cache(&cache_dados, part);
        if (!b) return FAT_ERRO_SD;
    }
    if (le16(b + 11) != 512 || b[13] == 0 || (b[13] & (b[13] - 1))) return FAT_ERRO_FORMATO;

    fat_vol.lba_part = part;
    fat_vol.setores_clus = b[13];
    res = le16(b + 14);
    nfats = b[16];
    nraiz = le16(b + 17);
    tot = le16(b + 19);
    if (!tot) tot = le32(b + 32);
    fatsz = le16(b + 22);
    if (!fatsz) fatsz = le32(b + 36);

    fat_vol.setores_raiz = (u16)((nraiz * 32 + 511) / 512);
    fat_vol.lba_fat = part + res;
    fat_vol.lba_raiz = fat_vol.lba_fat + nfats * fatsz;
    fat_vol.lba_dados = fat_vol.lba_raiz + fat_vol.setores_raiz;
    sistema = res + nfats * fatsz + fat_vol.setores_raiz;
    fat_vol.clusters = (tot - sistema) / fat_vol.setores_clus;

    /* o tipo vem da contagem de clusters, nao do texto do boot sector */
    if (fat_vol.clusters < 4085) return FAT_ERRO_FORMATO;     /* FAT12 */
    if (fat_vol.clusters < 65525) {
        fat_vol.tipo = 16;
        fat_vol.cluster_raiz = 0;
    } else {
        fat_vol.tipo = 32;
        fat_vol.cluster_raiz = le32(b + 44);
    }
    return FAT_OK;
}

/* -- diretorios */
static void dir_no_cluster(FatDir *d, u32 cluster)
{
    if (cluster == 0 && fat_vol.tipo == 32)
        cluster = fat_vol.cluster_raiz;
    d->cluster = cluster;
    d->indice = 0;
    d->setor_no_clus = 0;
    d->fim = 0;
    d->setor = cluster ? cluster_lba(cluster) : fat_vol.lba_raiz;
}

static void dir_avancar(FatDir *d)
{
    if (++d->indice < 16) return;
    d->indice = 0;
    d->setor_no_clus++;
    if (d->cluster == 0) {
        if (d->setor_no_clus >= fat_vol.setores_raiz) d->fim = 1;
        else d->setor++;
        return;
    }
    if (d->setor_no_clus < fat_vol.setores_clus) {
        d->setor++;
        return;
    }
    d->cluster = prox_cluster(d->cluster);
    if (d->cluster == FIM_CADEIA) {
        d->fim = 1;
        return;
    }
    d->setor = cluster_lba(d->cluster);
    d->setor_no_clus = 0;
}

/* nome longo (UCS-2) -> UTF-8; fora do Latin-1 vira "_" */
static void para_utf8(const u16 *ucs, u8 n, char *out, u8 max)
{
    u8 i, j = 0;
    for (i = 0; i < n && ucs[i] && j + 2 < max; i++) {
        u16 c = ucs[i];
        if (c >= 0x20 && c < 0x7F) {
            out[j++] = (char)c;
        } else if (c >= 0xA0 && c <= 0xFF) {
            out[j++] = (char)(0xC0 | (c >> 6));
            out[j++] = (char)(0x80 | (c & 0x3F));
        } else {
            out[j++] = '_';
        }
    }
    out[j] = 0;
}

static u8 soma_nome_curto(const u8 *p)
{
    u8 s = 0, i;
    for (i = 0; i < 11; i++)
        s = (u8)(((s & 1) << 7) + (s >> 1) + p[i]);
    return s;
}

/* byte 12: bits 3 e 4 marcam nome/extensao em minusculas (Windows) */
static void nome_curto(const u8 *p, char *out)
{
    u8 i, n = 0;
    u8 minusc_nome = p[12] & 0x08, minusc_ext = p[12] & 0x10;
    for (i = 0; i < 8 && p[i] != ' '; i++) {
        char c = (char)(i == 0 && p[0] == 0x05 ? 0xE5 : p[i]);
        if (minusc_nome && c >= 'A' && c <= 'Z') c += 32;
        out[n++] = c;
    }
    if (p[8] != ' ') {
        out[n++] = '.';
        for (i = 8; i < 11 && p[i] != ' '; i++) {
            char c = (char)p[i];
            if (minusc_ext && c >= 'A' && c <= 'Z') c += 32;
            out[n++] = c;
        }
    }
    out[n] = 0;
}

static u16 tam_sem_barra(const char *s)
{
    u16 n = str_tam(s);
    while (n && s[n - 1] == '/') n--;
    return n;
}

static s8 pasta_guardada(const char *caminho)
{
    u16 n = tam_sem_barra(caminho), i, j;
    for (i = 0; i < PASTAS_GUARDADAS; i++) {
        const char *g = pastas[i].caminho;
        if (!g[0] || tam_sem_barra(g) != n) continue;
        for (j = 0; j < n && maiuscula(g[j]) == maiuscula(caminho[j]); j++) ;
        if (j == n) return (s8)i;
    }
    return -1;
}

static void guardar_pasta(const char *caminho, u32 cluster)
{
    u16 n = tam_sem_barra(caminho);
    if (n >= sizeof(pastas[0].caminho)) return;
    memcpy(pastas[pasta_prox].caminho, caminho, n);
    pastas[pasta_prox].caminho[n] = 0;
    pastas[pasta_prox].cluster = cluster;
    pasta_prox = (u8)((pasta_prox + 1) % PASTAS_GUARDADAS);
}

static u8 eh_ponto(const char *n)
{
    return n[0] == '.' && (n[1] == 0 || (n[1] == '.' && n[2] == 0));
}

u8 fat_dir_abrir(FatDir *d, const char *caminho)
{
    char parte[FAT_NOME_MAX];
    FatEntrada e;
    const char *inteiro = caminho;
    s8 g = pasta_guardada(caminho);
    if (g >= 0) {
        dir_no_cluster(d, pastas[g].cluster);
        return FAT_OK;
    }
    dir_no_cluster(d, fat_vol.cluster_raiz);
    for (;;) {
        u8 n = 0;
        while (*caminho == '/') caminho++;
        if (!*caminho) {
            guardar_pasta(inteiro, d->cluster);
            return FAT_OK;
        }
        while (*caminho && *caminho != '/' && n < FAT_NOME_MAX - 1)
            parte[n++] = *caminho++;
        parte[n] = 0;
        do {
            if (!fat_dir_ler(d, &e)) return FAT_NAO_ACHOU;
        } while (!(e.atr & FAT_ATR_PASTA) || !str_igual_sem_caixa(e.nome, parte));
        dir_no_cluster(d, e.cluster);
    }
}

u8 fat_dir_ler(FatDir *d, FatEntrada *e)
{
    static const u8 pos_lfn[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    u16 lfn[FAT_NOME_MAX];
    u8 lfn_ok = 0, lfn_soma = 0;

    for (; !d->fim; dir_avancar(d)) {
        const u8 *p = ler_cache(&cache_dados, d->setor);
        if (!p) break;
        p += d->indice * 32;

        if (p[0] == 0x00) break;                       /* fim da pasta */
        if (p[0] == 0xE5) { lfn_ok = 0; continue; }     /* apagada */

        if (p[11] == 0x0F) {                            /* pedaco de nome longo */
            u8 seq = p[0] & 0x1F, i;
            if (p[0] & 0x40) {
                memset(lfn, 0, sizeof(lfn));
                lfn_ok = 1;
                lfn_soma = p[13];
            }
            if (lfn_ok && seq >= 1) {
                u16 base = (u16)((seq - 1) * 13);
                for (i = 0; i < 13; i++) {
                    u16 c = le16(p + pos_lfn[i]);
                    if (c == 0x0000 || c == 0xFFFF) break;
                    if (base + i < FAT_NOME_MAX - 1)
                        lfn[base + i] = c;
                }
            }
            continue;
        }
        if (p[11] & 0x08) { lfn_ok = 0; continue; }     /* rotulo do volume */

        if (lfn_ok && lfn_soma == soma_nome_curto(p) && lfn[0])
            para_utf8(lfn, FAT_NOME_MAX, e->nome, FAT_NOME_MAX);
        else
            nome_curto(p, e->nome);
        lfn_ok = 0;
        if (eh_ponto(e->nome)) continue;
        e->atr = p[11];
        e->tam = le32(p + 28);
        e->cluster = le16(p + 26);
        if (fat_vol.tipo == 32)
            e->cluster |= (u32)le16(p + 20) << 16;
        dir_avancar(d);
        return 1;
    }
    d->fim = 1;
    return 0;
}

u8 fat_achar(const char *caminho, FatEntrada *e)
{
    char pasta[128];
    const char *nome = caminho, *s;
    FatDir d;
    u16 n;
    for (s = caminho; *s; s++)
        if (*s == '/') nome = s + 1;
    n = (u16)(nome - caminho);
    if (n >= sizeof(pasta)) return FAT_NAO_ACHOU;
    memcpy(pasta, caminho, n);
    pasta[n] = 0;
    if (fat_dir_abrir(&d, pasta)) return FAT_NAO_ACHOU;
    while (fat_dir_ler(&d, e))
        if (str_igual_sem_caixa(e->nome, nome)) return FAT_OK;
    return FAT_NAO_ACHOU;
}

/* -- arquivos */
u8 fat_arq_abrir(FatArq *a, const char *caminho)
{
    FatEntrada e;
    if (fat_achar(caminho, &e) || (e.atr & FAT_ATR_PASTA)) return FAT_NAO_ACHOU;
    fat_arq_de(a, e.cluster, e.tam);
    return FAT_OK;
}

void fat_arq_de(FatArq *a, u32 cluster, u32 tam)
{
    a->cluster_ini = a->cluster = cluster;
    a->tam = tam;
    a->pos = 0;
}

u32 fat_arq_ler(FatArq *a, void *buf, u32 n)
{
    u8 *dst = (u8 *)buf;
    u32 lidos = 0;
    while (n && a->pos < a->tam && a->cluster != FIM_CADEIA) {
        u32 setor = (a->pos >> 9) & (fat_vol.setores_clus - 1);
        u16 off = (u16)(a->pos & 511);
        u32 k = min_u32(min_u32(512 - off, n), a->tam - a->pos);
        const u8 *p = ler_cache(&cache_dados, cluster_lba(a->cluster) + setor);
        if (!p) break;
        memcpy(dst, p + off, k);
        dst += k;
        n -= k;
        lidos += k;
        a->pos += k;
        if (a->pos < a->tam && (a->pos & (bytes_cluster() - 1)) == 0)
            a->cluster = prox_cluster(a->cluster);
    }
    return lidos;
}

u16 fat_arq_ler_setores(FatArq *a, void *buf, u16 n)
{
    u8 *dst = (u8 *)buf;
    u16 lidos = 0;
    if (a->pos & 511) return 0;
    while (n && a->pos < a->tam && a->cluster != FIM_CADEIA) {
        u32 setor = (a->pos >> 9) & (fat_vol.setores_clus - 1);
        u32 resto = (a->tam - a->pos + 511) >> 9;
        u32 k = fat_vol.setores_clus - setor;    /* ate o fim do cluster */
        u32 ultimo = a->cluster, lidos_agora;
        /* clusters em sequencia no disco viram uma leitura so */
        while (k < n && k < resto && prox_cluster(ultimo) == ultimo + 1) {
            ultimo++;
            k += fat_vol.setores_clus;
        }
        lidos_agora = min_u32(min_u32(k, n), resto);
        if (sd_ler(cluster_lba(a->cluster) + setor, (u16)lidos_agora, dst)) break;
        dst += lidos_agora << 9;
        n -= (u16)lidos_agora;
        lidos += (u16)lidos_agora;
        a->pos = min_u32(a->pos + (lidos_agora << 9), a->tam);
        if (a->pos >= a->tam) break;
        if (lidos_agora == k)                  /* parou no fim de "ultimo" */
            a->cluster = prox_cluster(ultimo);
        else                                   /* parou dentro da sequencia */
            a->cluster += (setor + lidos_agora) / fat_vol.setores_clus;
    }
    return lidos;
}

u32 fat_arq_lba(const FatArq *a, u32 setor)
{
    u32 alvo = setor / fat_vol.setores_clus;
    if (setor >= (a->tam + 511) >> 9) return 0;
    if (cursor.ini != a->cluster_ini || alvo < cursor.indice) {
        cursor.ini = a->cluster_ini;
        cursor.indice = 0;
        cursor.cluster = a->cluster_ini;
    }
    while (cursor.indice < alvo) {
        u32 c = prox_cluster(cursor.cluster);
        if (c == FIM_CADEIA) {
            cursor.ini = 0;
            return 0;
        }
        cursor.cluster = c;
        cursor.indice++;
    }
    return cluster_lba(cursor.cluster) + (setor & (fat_vol.setores_clus - 1));
}
