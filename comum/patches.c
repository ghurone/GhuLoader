/* patches.c - patches de save (.PAT de configurador/patches_cartao.py).
 * Cada escrita de byte na SRAM do jogo vira $Axxx; o descritor da instrucao
 * original vai para a tabela do linha_a.s, no espaco do jogo. */
#include "patches.h"
#include "jogo.h"
#include "fat.h"
#include "util.h"

#define PAT_CAB_V1   24
#define PAT_CAB_V2   32      /* + fim da faixa trocada pelo $A130F1 */
#define PAT_CAB_V3   48      /* + pinos e tipo do EEPROM */
#define PAT_ENTRADA  22      /* endereco, word original, descritor de 16 bytes */
#define DESCRITOR    16

extern char linha_a_ini[], residente_fim[];

u32 patches_banco_fim;

static u32 tam_residente(void)
{
    return (u32)(residente_fim - linha_a_ini + 1) & ~1UL;
}

void residente_instalar(void)
{
    sdram_escrever(jogo.end_jogo + LINHA_A_END, linha_a_ini, tam_residente());
}

/* O residente fica fora da imagem conferida no Reset, e o firmware pode
 * sobrescrever essa parte da SDRAM no boot. */
u8 patches_reinstalar(void)
{
    u32 tam = tam_residente();
    sdram_ler(jogo.end_jogo + LINHA_A_END, jogo_bloco, tam);
    if (memcmp(jogo_bloco, linha_a_ini, tam) == 0) return PATCH_INTACTO;
    residente_instalar();
    return PATCH_REFEITO;
}

static u16 cab;

static const u8 *entrada(const u8 *pat, u16 i)
{
    return pat + cab + (u32)i * PAT_ENTRADA;
}

static u8 eh_dma(const u8 *pat, u16 i)
{
    u8 op = entrada(pat, i)[6];
    return op == OP_DMA_W || op == OP_DMA_L;
}

static u8 eh_word(const u8 *pat, u16 i)
{
    u8 op = entrada(pat, i)[6];
    return op == OP_SRAM_W || op == OP_SRAM_L;
}

u32 patches_eeprom_tam(void)
{
    u16 v[8];
    if (jogo.tam_jogo > RESIDENTE_INI) return 0;
    sdram_ler(jogo.end_jogo + EE_EST, v, sizeof(v));
    return v[0] == EE_LIGADO ? (u32)v[6] + 1 : 0;
}

/* liga a imitacao do chip: estado de repouso, memoria em $FF como num chip
 * novo (o save, se houver, vem depois) e o SDA alto onde o jogo le */
static void eeprom_ligar(const u8 *p)
{
    static u16 ff[128];
    EepromEstado e;
    u32 k, tam;
    u16 repouso;
    memset(&e, 0, sizeof(e));
    e.ativo = EE_LIGADO;
    e.scl_bit = p[0];
    e.sda_bit = p[1];
    e.out_bit = p[2];
    e.so_impar = p[3];
    e.adr_bits = p[4];
    e.mascara = le16_be(p + 6);
    e.pagina = le16_be(p + 8);
    e.leitura = le32_be(p + 10);
    e.sda = e.scl = e.sda_ant = e.scl_ant = 1;
    sdram_escrever(jogo.end_jogo + EE_EST, &e, sizeof(e));
    memset(ff, 0xFF, sizeof(ff));
    tam = (u32)e.mascara + 1;
    for (k = 0; k < tam; k += sizeof(ff))
        sdram_escrever(jogo.end_jogo + EE_DADOS + k, ff, min_u32(tam - k, sizeof(ff)));
    /* fora da ROM: sem jogo_escrever_word, que mexe na soma da imagem */
    repouso = (u16)(1 << e.out_bit);
    sdram_escrever(jogo.end_jogo + 0x200000UL, &repouso, 2);
    if (e.leitura) sdram_escrever(jogo.end_jogo + (e.leitura & ~1UL), &repouso, 2);
}

/* com_save = 0: so os disparos de DMA (e os pinos do EEPROM). Devolve
 * quantas escritas de byte foram trocadas: 0 = o jogo grava com word, e o
 * vigia soma a SRAM para pegar as escritas que o .PAT nao tem. Num EEPROM
 * conta tambem as de word: qualquer valor acima de 0 liga o vigia. */
s16 patches_aplicar(const char *caminho, u8 com_save)
{
    const u8 *pat = (const u8 *)jogo_bloco;
    const u8 *c = jogo.cabecalho;
    FatArq a;
    u16 n, i, soma = 0, saves = 0, words = 0, dmas = 0, versao;
    static const u16 desligado = 0;
    u8 eeprom;
    patches_banco_fim = 0;
    sdram_escrever(jogo.end_jogo + EE_EST, &desligado, 2);
    if (fat_arq_abrir(&a, caminho) || a.tam < PAT_CAB_V1 || a.tam > JOGO_BLOCO_BYTES) return 0;
    if (fat_arq_ler(&a, jogo_bloco, a.tam) != a.tam || memcmp(pat, "FPAT", 4)) return 0;
    versao = le16_be(pat + 4);
    cab = versao >= 3 ? PAT_CAB_V3 : versao == 2 ? PAT_CAB_V2 : PAT_CAB_V1;
    /* os pinos do EEPROM valem mesmo sem save: sem eles o jogo nao acha o chip */
    eeprom = versao >= 3;
    n = le16_be(pat + 6);
    if (cab + (u32)n * PAT_ENTRADA > a.tam || n > 0x1000) return 0;
    /* so na mesma ROM: codigo e checksum do cabecalho, e cada word original */
    if (memcmp(pat + 8, c + 0x180, 16)) return -1;
    for (i = 0; i < n; i++) {
        const u8 *e = entrada(pat, i);
        if (jogo_ler_word(le32_be(e)) != le16_be(e + 4)) return -1;
        if (eh_dma(pat, i)) dmas++;
        else if (!com_save && !eeprom) continue;
        else if (eh_word(pat, i)) words++;
        else saves++;
    }
    if (!saves && !words && !dmas) return 0;
    residente_instalar();
    for (i = 0; i < n; i++)
        sdram_escrever(jogo.end_jogo + LINHA_A_TABELA + (u32)i * DESCRITOR, entrada(pat, i) + 6, DESCRITOR);
    jogo_escrever_word(0x28, (u16)(LINHA_A_END >> 16));    /* vetor 10 */
    jogo_escrever_word(0x2A, (u16)LINHA_A_END);
    for (i = 0; i < n; i++) {
        const u8 *e = entrada(pat, i);
        if (!com_save && !eeprom && !eh_dma(pat, i)) continue;
        soma += (u16)((0xA000 | i) - le16_be(e + 4));
        jogo_escrever_word(le32_be(e), (u16)(0xA000 | i));
    }
    /* jogos que conferem a soma da ROM (Beyond Oasis, King Colossus...)
     * travariam com o patch: o checksum do cabecalho acompanha as trocas */
    jogo_escrever_word(0x18E, (u16)(jogo_ler_word(0x18E) + soma));
    if (cab >= PAT_CAB_V2 && com_save) patches_banco_fim = le32_be(pat + 24);
    if (eeprom) eeprom_ligar(pat + PAT_CAB_V2);
    /* no EEPROM o chip e que marca o save: o vigia precisa ficar ligado
     * mesmo quando os pinos so recebem word (EA, Acclaim) */
    if (!com_save) return 0;
    return (s16)(eeprom ? saves + words : saves);
}
