/* capa.c - capa ou tela do jogo na coluna da esquerda */
#include "capa.h"
#include "tela.h"
#include "texto.h"
#include "md.h"
#include "fat.h"
#include "jogo.h"
#include "util.h"

#define V_CAPA   830        /* 13x18 blocos */
#define COL      2
#define LIN      6
#define LARG     13
#define ALT      18

static void mapa(const u8 *paleta_do_bloco, u8 bx, u8 by)
{
    u8 x, y;
    u16 bloco = V_CAPA;
    for (y = 0; y < ALT; y++) {
        vdp_vram_endereco((u16)(PLANO_A + ((LIN + y) * PLANO_LARG + COL) * 2));
        for (x = 0; x < LARG; x++) {
            if (x < bx && y < by)
                VDP_DATA16 = (u16)(((1 + paleta_do_bloco[y * bx + x]) << 13) | bloco++);
            else
                VDP_DATA16 = 0;
        }
    }
}

void capa_mostrar(const u8 *d)
{
    u8 bx = d[6], by = d[7], v2 = d[4] >= 2, n_pal = v2 ? d[8] : 2, p, i;
    u16 n = (u16)bx * by, k;
    const u16 *pal = (const u16 *)(d + (v2 ? 10 : 8));
    const u8 *mapa_blocos = (const u8 *)(pal + 16 * n_pal);
    /* o 68000 le long em endereco par: os blocos nao precisam de alinhamento 4 */
    const u32 *blocos = (const u32 *)(mapa_blocos + ((n + 1) & ~1));
    if (memcmp(d, "FITA", 4) || bx > LARG || by > ALT || n_pal > 3) return;
    for (p = 0; p < n_pal; p++)                        /* paletas 1-3; a 0 e do menu */
        for (i = 1; i < 16; i++)
            vdp_cor((u8)(16 * (p + 1) + i), pal[16 * p + i]);
    vdp_vram_endereco(V_CAPA * 32);
    for (k = 0; k < n; k++, blocos += 8) {
        VDP_DATA32 = blocos[0]; VDP_DATA32 = blocos[1]; VDP_DATA32 = blocos[2]; VDP_DATA32 = blocos[3];
        VDP_DATA32 = blocos[4]; VDP_DATA32 = blocos[5]; VDP_DATA32 = blocos[6]; VDP_DATA32 = blocos[7];
    }
    mapa(mapa_blocos, bx, by);
    tela_moldura(by);
}

/* sem imagem: caixa cinza com o nome quebrado em linhas de ate 92 px */
void capa_vazia(const char *nome)
{
    Faixa f;
    char linha[48];
    const char *p = nome;
    s16 y = 52;
    u8 x, yy;
    u16 bloco = V_CAPA;
    f.px = (u32 *)jogo_bloco;
    f.larg = LARG;
    f.alt = ALT;
    f.vram = V_CAPA;
    faixa_limpar(&f, C_SOMBRA);
    while (*p && y < 130) {
        u8 fim = 0;
        for (;;) {
            u8 j = fim;
            while (p[j] == ' ') j++;
            while (p[j] && p[j] != ' ') j++;
            if (j >= sizeof(linha) || j == fim) break;
            memcpy(linha, p, j);
            linha[j] = 0;
            if (fim && texto_largura(linha, &fonte_texto) > 92) break;
            fim = j;
        }
        if (!fim) fim = 1;
        memcpy(linha, p, fim);
        linha[fim] = 0;
        faixa_texto(&f, (s16)((104 - texto_largura(linha, &fonte_texto)) / 2), y, linha,
                    &fonte_texto, C_BRANCO, 96);
        p += fim;
        while (*p == ' ') p++;
        y += 13;
    }
    faixa_enviar(&f);
    tela_moldura(ALT);
    for (yy = 0; yy < ALT; yy++) {                     /* paleta 0: cores da interface */
        vdp_vram_endereco((u16)(PLANO_A + ((LIN + yy) * PLANO_LARG + COL) * 2));
        for (x = 0; x < LARG; x++) VDP_DATA16 = bloco++;
    }
}

void caminho_do_jogo(char *dst, u16 max, const char *rom, const char *pasta, const char *ext)
{
    /* /TECTOY/ROM/ROM1/SONIC 3.BIN -> <pasta>ROM1/SONIC 3<ext> */
    const char *resto = rom;
    u16 n;
    if (str_comeca_com(rom, "/TECTOY/ROM/")) resto = rom + 12;
    else if (*resto == '/') resto++;
    str_copiar(dst, pasta, max);
    str_juntar(dst, resto, max);
    n = str_tam(dst);
    while (n && dst[n - 1] != '.' && dst[n - 1] != '/') n--;
    if (n && dst[n - 1] == '.') dst[n - 1] = 0;
    str_juntar(dst, ext, max);
}

/* setores inteiros direto no bloco, sem passar pelo cache do FAT */
u8 capa_carregar_de(FatArq *a)
{
    u16 setores = (u16)((a->tam + 511) >> 9);
    if (a->tam > JOGO_BLOCO_BYTES || fat_arq_ler_setores(a, jogo_bloco, setores) != setores) return 1;
    capa_mostrar((const u8 *)jogo_bloco);
    return 0;
}

/* a pasta das capas de uma pasta de ROMs (a mesma conta de caminho_do_jogo) */
void capa_pasta(char *dst, u16 max, const char *pasta_rom)
{
    const char *resto = pasta_rom;
    if (str_comeca_com(pasta_rom, "/TECTOY/ROM/")) resto = pasta_rom + 12;
    else if (*resto == '/') resto++;
    str_copiar(dst, "/TECTOY/CAPAS/", max);
    str_juntar(dst, resto, max);
}
