/* jogo.c - carga do jogo na SDRAM, bilhete do Reset e salto */
#include "jogo.h"
#include "rk2500.h"
#include "md.h"
#include "fat.h"
#include "util.h"
#include "sd.h"

#define SDRAM_TAM   0x800000UL   /* EM638165, 64 Mbit */
#define JANELA      0x400000UL
#define SALTO_RAM   0xFF70C4UL   /* o mesmo lugar da Tectoy; salto.s preserva */
#define RAM_INICIO  0xFF0000UL

JogoInfo jogo;
char jogo_caminho[200];
JogoExtra jogo_extras[JOGO_MAX_EXTRAS];
u16 jogo_n_extras;
u16 jogo_bloco[JOGO_BLOCO_BYTES / 2] RAM_ALTA;

extern char salto_jogo_ini[], salto_jogo_fim[];

/* -- janela da SDRAM. Com ela aberta a ROM some: so codigo e dados na RAM. */
NA_RAM static void janela_abrir(RkRapido *c, u16 *jc_ant, u32 end)
{
    rk_rapido_entrar(c);
    *jc_ant = RK_JUMP_CTRL;
    rk_jump_ctrl(0x0010);
    RK_SDRAM_END_ALTO = (u16)(end >> 16);
    RK_SDRAM_END_BAIXO = (u16)end;
}

NA_RAM static void janela_fechar(const RkRapido *c, u16 jc_ant)
{
    rk_jump_ctrl(jc_ant);
    rk_rapido_sair(c);
}

NA_RAM void escrever_ram(u32 end, const u16 *s, u32 bytes)
{
    RkRapido c;
    u16 jc;
    volatile u32 *d = (volatile u32 *)JANELA;
    const u32 *s4 = (const u32 *)s;
    janela_abrir(&c, &jc, end);
    for (; bytes >= 4; bytes -= 4) *d++ = *s4++;
    if (bytes) *(volatile u16 *)d = *(const u16 *)s4;
    janela_fechar(&c, jc);
}

void sdram_escrever(u32 end, const void *src, u32 bytes)
{
    static u16 ponte[128];
    const u8 *s = (const u8 *)src;
    if ((u32)s >= RAM_INICIO) {
        escrever_ram(end, (const u16 *)s, bytes);
        return;
    }
    while (bytes) {
        u32 n = min_u32(bytes, sizeof(ponte));
        memcpy(ponte, s, n);
        escrever_ram(end, ponte, n);
        end += n;
        s += n;
        bytes -= n;
    }
}

NA_RAM void sdram_ler(u32 end, void *dst, u32 bytes)
{
    RkRapido c;
    u16 jc;
    u32 *d = (u32 *)dst;
    volatile const u32 *s = (volatile const u32 *)JANELA;
    janela_abrir(&c, &jc, end);
    for (; bytes >= 4; bytes -= 4) *d++ = *s++;
    if (bytes) *(u16 *)d = *(volatile const u16 *)s;
    janela_fechar(&c, jc);
}

/* soma de longs direto na janela (bytes ate 1 MB, multiplo de 4) */
NA_RAM static u32 sdram_somar(u32 end, u32 bytes)
{
    RkRapido c;
    u16 jc;
    u32 s = 0;
    volatile const u32 *p = (volatile const u32 *)JANELA;
    janela_abrir(&c, &jc, end);
    for (; bytes >= 32; bytes -= 32, p += 8)
        s += p[0] + p[1] + p[2] + p[3] + p[4] + p[5] + p[6] + p[7];
    for (; bytes >= 4; bytes -= 4) s += *p++;
    janela_fechar(&c, jc);
    return s;
}

/* -- carga */
void jogo_preparar(void)
{
    jogo.end_menu = ((u32)RK_68K_END_ALTO << 16) | RK_68K_END_BAIXO;
    /* $80000 no console; o Reset de volta ao jogo foi testado com ele */
    jogo.end_jogo = (jogo.end_menu + 0x60000UL) & ~0xFFFFUL;
}

/* .SMD: 512 bytes de cabecalho e blocos de 16 KB com os bytes impares da
 * ROM na primeira metade e os pares na segunda */
#define SMD_CAB    512UL
#define SMD_BLOCO  16384UL

static u8 eh_smd(const char *caminho, u32 tam)
{
    return str_termina_com(caminho, ".SMD") && (tam & (SMD_BLOCO - 1)) == SMD_CAB;
}

static void intercalar(u8 *d, const u8 *pares, const u8 *impares, u16 n)
{
    u16 i;
    for (i = 0; i < n; i++) {
        d[2 * i] = pares[i];
        d[2 * i + 1] = impares[i];
    }
}

/* metade impar do bloco em jogo_bloco; a par vem setor a setor */
static u8 carregar_smd(FatArq *a, void (*progresso)(u32, u32))
{
    static u16 pares[256], saida[512];
    u32 pos = 0, total = a->tam - SMD_CAB;
    u16 k;
    if (fat_arq_ler_setores(a, pares, 1) != 1) return JOGO_ERRO_LEITURA;
    while (pos < total) {
        if (fat_arq_ler_setores(a, jogo_bloco, 16) != 16) return JOGO_ERRO_LEITURA;
        for (k = 0; k < 16; k++) {
            if (fat_arq_ler_setores(a, pares, 1) != 1) return JOGO_ERRO_LEITURA;
            intercalar((u8 *)saida, (const u8 *)pares, (const u8 *)jogo_bloco + k * 512, 512);
            if (pos == 0) memcpy(jogo.cabecalho, saida, 512);
            jogo.soma += soma_longs((const u32 *)saida, sizeof(saida));
            sdram_escrever(jogo.end_jogo + pos, saida, sizeof(saida));
            pos += sizeof(saida);
        }
        if (progresso) progresso(pos, total);
    }
    return JOGO_OK;
}

u8 jogo_ler_cabecalho(const char *caminho, u8 *c)
{
    static u16 pares[256], impares[256];
    FatArq a;
    u32 lba_impar, lba_par;
    if (fat_arq_abrir(&a, caminho)) return 1;
    if (!eh_smd(caminho, a.tam)) return fat_arq_ler(&a, c, 512) != 512;
    /* os 512 primeiros bytes da ROM: 256 impares no setor 1, 256 pares no 17 */
    lba_impar = fat_arq_lba(&a, 1);
    lba_par = fat_arq_lba(&a, 1 + SMD_BLOCO / 2 / 512);
    if (!lba_impar || !lba_par || sd_ler(lba_impar, 1, impares) || sd_ler(lba_par, 1, pares)) return 1;
    intercalar(c, (const u8 *)pares, (const u8 *)impares, 256);
    return 0;
}

static u8 carregar_bin(FatArq *a, void (*progresso)(u32, u32))
{
    u32 pos = 0;
    while (a->pos < a->tam) {
        u16 n = fat_arq_ler_setores(a, jogo_bloco, JOGO_BLOCO_BYTES / 512);
        u32 bytes = (u32)n << 9;
        if (!n) return JOGO_ERRO_LEITURA;
        if (pos == 0)
            memcpy(jogo.cabecalho, jogo_bloco, 512);
        jogo.soma += soma_longs((const u32 *)jogo_bloco, bytes);
        sdram_escrever(jogo.end_jogo + pos, jogo_bloco, bytes);
        pos += bytes;
        if (progresso) progresso(min_u32(pos, a->tam), a->tam);
    }
    return JOGO_OK;
}

u8 jogo_carregar(const char *caminho, void (*progresso)(u32, u32))
{
    FatArq a;
    u8 r, smd;
    if (fat_arq_abrir(&a, caminho)) return JOGO_ERRO_ABRIR;
    if (jogo.end_jogo + a.tam > SDRAM_TAM) return JOGO_ERRO_GRANDE;
    smd = eh_smd(caminho, a.tam);
    jogo.tam_jogo = smd ? a.tam - SMD_CAB : a.tam;
    jogo.soma = 0;
    r = smd ? carregar_smd(&a, progresso) : carregar_bin(&a, progresso);
    if (r) return r;
    sdram_ler(jogo.end_jogo, jogo_bloco, 512);
    if (memcmp(jogo_bloco, jogo.cabecalho, 512) != 0) return JOGO_ERRO_VERIFICA;
    return JOGO_OK;
}

u8 jogo_conferir_imagem(void (*progresso)(u32, u32))
{
    u32 pos = 0, soma = 0;
    u32 total = (jogo.tam_jogo + 511) & ~511UL;    /* a carga e em setores */
    while (pos < total) {
        u32 n = min_u32(total - pos, 0x10000UL);
        soma += sdram_somar(jogo.end_jogo + pos, n);
        pos += n;
        if (progresso && (pos & 0x3FFFF) == 0) progresso(pos, total);
    }
    return soma != jogo.soma;
}

u16 jogo_ler_word(u32 end68k)
{
    u16 v;
    sdram_ler(jogo.end_jogo + end68k, &v, 2);
    return v;
}

void jogo_escrever_word(u32 end68k, u16 v)
{
    u32 delta = (u32)v - jogo_ler_word(end68k);
    /* a soma e de longs big-endian: a word do endereco multiplo de 4 e a alta */
    jogo.soma += (end68k & 2) ? delta : delta << 16;
    sdram_escrever(jogo.end_jogo + end68k, &v, 2);
}

/* -- bilhete */
#define BILHETE_MAGICA 0x524B4A48UL   /* "RKJH" (a soma mudou de words para longs) */

typedef struct {
    u32  magica;
    u32  end_jogo;
    u32  tam_jogo;
    u32  soma;
    char caminho[200];
    u8   cab[256];        /* $100-$1FF do jogo */
    u16  n_extras;
    JogoExtra extras[JOGO_MAX_EXTRAS];
    u8   livre[6];
} Bilhete;                /* 512 bytes */

static Bilhete bilhete;

static u32 end_bilhete(void)
{
    return jogo.end_menu + JOGO_BILHETE_OFF;
}

void jogo_marcar(const char *caminho)
{
    memset(&bilhete, 0, sizeof(bilhete));
    bilhete.magica = BILHETE_MAGICA;
    bilhete.end_jogo = jogo.end_jogo;
    bilhete.tam_jogo = jogo.tam_jogo;
    bilhete.soma = jogo.soma;
    str_copiar(bilhete.caminho, caminho, sizeof(bilhete.caminho));
    memcpy(bilhete.cab, jogo.cabecalho + 0x100, 256);
    bilhete.n_extras = jogo_n_extras;
    memcpy(bilhete.extras, jogo_extras, sizeof(jogo_extras));
    sdram_escrever(end_bilhete(), &bilhete, sizeof(bilhete));
}

void jogo_esquecer(void)
{
    memset(&bilhete, 0, sizeof(bilhete));
    sdram_escrever(end_bilhete(), &bilhete, sizeof(bilhete));
}

u8 jogo_retorno(void)
{
    u8 *cab = (u8 *)jogo_bloco;
    sdram_ler(end_bilhete(), &bilhete, sizeof(bilhete));
    if (bilhete.magica != BILHETE_MAGICA || bilhete.end_jogo != jogo.end_jogo)
        return 0;
    sdram_ler(bilhete.end_jogo + 0x100, cab, 256);
    /* o .PAT acerta o checksum ($18E) na SDRAM; o bilhete tem o original,
     * que e o da chave do save */
    cab[0x8E] = bilhete.cab[0x8E];
    cab[0x8F] = bilhete.cab[0x8F];
    if (memcmp(cab, bilhete.cab, 256) != 0) return 0;
    jogo.tam_jogo = bilhete.tam_jogo;
    jogo.soma = bilhete.soma;
    memcpy(jogo.cabecalho + 0x100, bilhete.cab, 256);
    str_copiar(jogo_caminho, bilhete.caminho, sizeof(jogo_caminho));
    jogo_n_extras = bilhete.n_extras <= JOGO_MAX_EXTRAS ? bilhete.n_extras : 0;
    memcpy(jogo_extras, bilhete.extras, sizeof(jogo_extras));
    return 1;
}

/* -- salto */
static const u8 z80_le_banco[] = {0xF3, 0x3A, 0x00, 0x80, 0x76};   /* di; ld a,(8000h); halt */

void jogo_iniciar(void)
{
    void (*salto)(u32) = (void (*)(u32))SALTO_RAM;
    depuracao_etapa = "JOGO: INICIAR";

    __asm__ volatile ("move.w #0x2700,%%sr" ::: "memory");
    rk_sys_mode(0x0017);
    RK_M68K_CLK = CLK_M68K_FIEL;
    RK_Z80_CLK = CLK_Z80_FIEL;
    RK_PSG_FREQ = PSG_FIEL;
    RK_FM_FREQ = FM_FIEL;
    RK_SYS_1008 |= 0x0010;            /* a Tectoy faz antes de todo jogo */
    {
        u16 i;
        for (i = 0; i < jogo_n_extras; i++)
            REG16(0xB00000UL + jogo_extras[i].off) = jogo_extras[i].valor;
    }

    /* o salto.s solta o Z80 para ler o banco uma vez: sem isso o DMA da
     * SDRAM repete as words (docs/video-e-dma.md) */
    z80_carregar(z80_le_banco, sizeof(z80_le_banco));

    /* Jogo_IniciarSDRAM da Tectoy: portas, Z80, PSG */
    REG8(0xA10009) = 0;
    REG8(0xA1000B) = 0;
    REG8(0xA1000D) = 0;
    Z80_BUSREQ = 0x0100;
    z80_reset(1);
    psg_silenciar();
    REG16(0xA1000C) &= 0xFBFF;

    /* salto.s muda o mapeamento, entao roda de uma copia na RAM */
    memcpy((void *)SALTO_RAM, salto_jogo_ini, (u32)(salto_jogo_fim - salto_jogo_ini));
    salto(jogo.end_jogo);
    for (;;) ;
}
