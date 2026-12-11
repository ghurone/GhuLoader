/* save.c - SRAM dos jogos no RKSAVES.BIN */
#include "save.h"
#include "jogo.h"
#include "fat.h"
#include "sd.h"
#include "util.h"
#include "patches.h"

#define SAVE_MAGICA   0x524B5356UL   /* "RKSV" */
#define DIR_SETORES   32
#define SLOT_SETORES  64
#define SLOT_BYTES    (SLOT_SETORES * 512UL)
#define POR_SETOR     8              /* entradas por setor do diretorio */
#define BLOCO_ENTRADAS 256
#define BLOCO_SETORES (DIR_SETORES + BLOCO_ENTRADAS * SLOT_SETORES)

typedef struct {
    u32  magica;
    char chave[48];      /* serial + checksum + nome internacional */
    u32  tam;
    u32  soma;
    u32  opcoes;         /* opcoes do jogo no lancador (save_opcoes_*) */
} SaveEntrada;           /* 64 bytes; tam = 0: so opcoes, ainda sem save */

typedef struct {
    u32  ini, bruto;     /* faixa da SRAM no espaco do jogo */
    u32  tam;            /* bytes guardados no cartao */
    u8   passo, fase;    /* 2 e 1/0: so os enderecos impares/pares */
    char chave[48];
    s16  slot;           /* -1 = erro no SD */
    u8   existe;
} Sram;

static u16 setor_dir[256];
static u16 dados[256];
static FatArq arq;

u8 save_info(const u8 *c, u32 *inicio, u32 *tam)
{
    u32 ini, fim;
    if (c[0x1B0] != 'R' || c[0x1B1] != 'A') return 0;
    ini = le32_be(c + 0x1B4) & ~1UL;
    fim = le32_be(c + 0x1B8) | 1UL;
    if (fim < ini || ini < 0x200000UL || fim >= 0x400000UL) return 0;
    *inicio = ini;
    *tam = fim - ini + 1;
    return 1;
}

static SaveEntrada *entrada(s16 slot)
{
    return (SaveEntrada *)setor_dir + slot % POR_SETOR;
}

/* setor dentro do bloco do slot */
static u32 lba_bloco(s16 slot, u32 setor)
{
    return fat_arq_lba(&arq, (u32)(slot / BLOCO_ENTRADAS) * BLOCO_SETORES + setor);
}

static u32 lba_dir(s16 slot)
{
    return lba_bloco(slot, (u32)(slot % BLOCO_ENTRADAS) / POR_SETOR);
}

static u32 lba_dados(s16 slot, u32 feito)
{
    return lba_bloco(slot, DIR_SETORES + (u32)(slot % BLOCO_ENTRADAS) * SLOT_SETORES + (feito >> 9));
}

u32 save_desvio_sram;

static u32 end_sram(const Sram *s, u32 feito)
{
    return jogo.end_jogo + s->ini + feito + save_desvio_sram;
}

/* Procura a entrada do jogo; sem ela, a primeira livre (slot -1 se cheio).
 * Deixa em setor_dir o setor da entrada escolhida. 0 = ok. */
static u8 achar_entrada(Sram *s)
{
    s16 livre = -1, primeiro;
    s16 total = (s16)(arq.tam / (BLOCO_SETORES * 512UL) * BLOCO_ENTRADAS);
    u8 i;
    s->existe = 0;
    for (primeiro = 0; primeiro < total; primeiro += POR_SETOR) {
        u32 lba = lba_dir(primeiro);
        if (!lba || sd_ler(lba, 1, setor_dir)) return 1;
        for (i = 0; i < POR_SETOR; i++) {
            SaveEntrada *e = (SaveEntrada *)setor_dir + i;
            s16 slot = (s16)(primeiro + i);
            if (e->magica != SAVE_MAGICA) {
                if (livre < 0) livre = slot;
            } else if (memcmp(e->chave, s->chave, 48) == 0) {
                s->existe = 1;
                s->slot = slot;
                return 0;
            }
        }
    }
    s->slot = livre;
    if (livre >= 0 && sd_ler(lba_dir(livre), 1, setor_dir)) return 1;
    return 0;
}

/* abre o RKSAVES.BIN e acha a entrada do jogo pelo cabecalho */
static u8 abrir_entrada(const u8 *c, Sram *s)
{
    if (fat_arq_abrir(&arq, SAVE_ARQUIVO)) return SAVE_SEM_ARQUIVO;
    memcpy(s->chave, c + 0x180, 14);
    memcpy(s->chave + 14, c + 0x18E, 2);
    memcpy(s->chave + 16, c + 0x150, 32);
    return achar_entrada(s) ? SAVE_ERRO_SD : SAVE_OK;
}

/* $1B2 bits 4-3: 11 so impares, 10 so pares (o outro byte nao existe no
 * cartucho e nao vai para o cartao), 00 os dois */
static u8 abrir(Sram *s)
{
    const u8 *c = jogo.cabecalho;
    u8 tipo = (u8)((c[0x1B2] >> 3) & 3);
    u32 eeprom = patches_eeprom_tam();
    if (eeprom) {
        /* a memoria do EEPROM imitado, byte a byte (patches.h) */
        s->ini = EE_DADOS;
        s->bruto = s->tam = eeprom;
        s->passo = 1;
        s->fase = 0;
        return abrir_entrada(c, s);
    }
    if (!save_info(c, &s->ini, &s->bruto)) return SAVE_SEM_SRAM;
    s->passo = tipo >= 2 ? 2 : 1;
    s->fase = tipo == 3;
    s->tam = s->bruto / s->passo;
    if (s->tam > SLOT_BYTES) return SAVE_GRANDE;
    return abrir_entrada(c, s);
}

static void ler_guardado(const Sram *s, u32 pos, u16 *dst, u32 bytes)
{
    static u16 bruto[512];
    const u8 *b = (const u8 *)bruto;
    u8 *d = (u8 *)dst;
    u32 i;
    if (s->passo == 1) {
        sdram_ler(end_sram(s, pos), dst, bytes);
        return;
    }
    sdram_ler(end_sram(s, pos * 2), bruto, bytes * 2);
    for (i = 0; i < bytes; i++) d[i] = b[i * 2 + s->fase];
}

static void escrever_guardado(const Sram *s, u32 pos, const u16 *src, u32 bytes)
{
    static u16 bruto[512];
    const u8 *o = (const u8 *)src;
    u8 *b = (u8 *)bruto;
    u32 i;
    if (s->passo == 1) {
        sdram_escrever(end_sram(s, pos), src, bytes);
        return;
    }
    for (i = 0; i < bytes; i++) {
        b[i * 2 + s->fase] = o[i];
        b[i * 2 + 1 - s->fase] = 0xFF;
    }
    sdram_escrever(end_sram(s, pos * 2), bruto, bytes * 2);
}

u8 save_restaurar(void)
{
    Sram s;
    u32 feito, guardado;
    u8 r = abrir(&s);
    if (r) return r;
    if (!s.existe || !entrada(s.slot)->tam) {
        /* como um cartucho novo */
        memset(dados, 0xFF, sizeof(dados));
        for (feito = 0; feito < s.tam; feito += 512)
            escrever_guardado(&s, feito, dados, min_u32(s.tam - feito, 512));
        return SAVE_OK;
    }
    /* save de antes (12/2026) com a faixa inteira */
    if (s.passo == 2 && entrada(s.slot)->tam == s.bruto) {
        s.passo = 1;
        s.tam = s.bruto;
    }
    guardado = min_u32(entrada(s.slot)->tam, s.tam);
    for (feito = 0; feito < guardado; feito += 512) {
        u32 lba = lba_dados(s.slot, feito);
        if (!lba || sd_ler(lba, 1, dados)) return SAVE_ERRO_SD;
        escrever_guardado(&s, feito, dados, min_u32(guardado - feito, 512));
    }
    return SAVE_OK;
}

static u32 soma_sram(const Sram *s)
{
    u32 feito, soma = 0;
    for (feito = 0; feito < s->tam; feito += 512) {
        u32 n = min_u32(s->tam - feito, 512);
        ler_guardado(s, feito, dados, n);
        soma += soma_words(dados, n >> 1);
    }
    return soma;
}

/* Setor por setor: le o do cartao, compara com a SRAM e so grava o que
 * mudou. Depois de gravar, o cartao so atende de novo reiniciado (ver
 * sd.h), entao sd_voltar vem antes de qualquer leitura seguinte. */
u8 save_gravar(u8 *gravou)
{
    static u16 buf[256];
    Sram s;
    SaveEntrada *e;
    u32 feito, soma;
    u8 r = abrir(&s), pendente = 0;
    *gravou = 0;
    if (r) return r;
    if (s.slot < 0) return SAVE_CHEIO;
    e = entrada(s.slot);
    soma = soma_sram(&s);
    if (s.existe && e->tam == s.tam && e->soma == soma) return SAVE_OK;

    for (feito = 0; feito < s.tam; feito += 512) {
        u32 bytes = min_u32(s.tam - feito, 512), lba;
        if (pendente && sd_voltar()) return SAVE_ERRO_SD;
        pendente = 0;
        lba = lba_dados(s.slot, feito);
        if (!lba || sd_ler(lba, 1, dados)) return SAVE_ERRO_SD;
        memset(buf, 0xFF, sizeof(buf));
        ler_guardado(&s, feito, buf, bytes);
        if (memcmp(dados, buf, bytes) == 0) continue;
        if (sd_escrever(lba, 1, buf)) return SAVE_ERRO_SD;
        pendente = *gravou = 1;
    }
    /* a entrada so muda num jogo novo; vai por ultimo: se faltar luz
     * antes, vale o save antigo */
    if (!s.existe || e->tam != s.tam) {
        u32 lba = lba_dir(s.slot);
        e->magica = SAVE_MAGICA;
        memcpy(e->chave, s.chave, 48);
        e->tam = s.tam;
        e->soma = soma;
        if (!s.existe) e->opcoes = 0;
        if (pendente && sd_voltar()) return SAVE_ERRO_SD;
        if (!lba || sd_escrever(lba, 1, setor_dir)) return SAVE_ERRO_SD;
        *gravou = 1;
    }
    return SAVE_OK;
}

/* setores do fim do arquivo (slot 255) para testes; i = 0 e o ultimo */
u32 save_lba_reserva(u16 i)
{
    u32 setores;
    if (fat_arq_abrir(&arq, SAVE_ARQUIVO)) return 0;
    setores = arq.tam >> 9;
    return i < setores ? fat_arq_lba(&arq, setores - 1 - i) : 0;
}

/* -- opcoes do jogo: guardadas na mesma entrada do save */
u8 save_opcoes_ler(const u8 *cabecalho, u32 *opcoes)
{
    Sram s;
    u8 r = abrir_entrada(cabecalho, &s);
    *opcoes = 0;
    if (r) return r;
    if (s.existe) *opcoes = entrada(s.slot)->opcoes;
    return SAVE_OK;
}

u8 save_opcoes_gravar(const u8 *cabecalho, u32 opcoes)
{
    static u32 lba;
    static const u16 *buf;
    Sram s;
    SaveEntrada *e;
    u8 r = abrir_entrada(cabecalho, &s);
    if (r) return r;
    if (s.slot < 0) return SAVE_CHEIO;
    e = entrada(s.slot);
    if (s.existe && e->opcoes == opcoes) return SAVE_OK;
    if (!s.existe) {
        e->magica = SAVE_MAGICA;
        memcpy(e->chave, s.chave, 48);
        e->tam = 0;
        e->soma = 0;
    }
    e->opcoes = opcoes;
    lba = lba_dir(s.slot);
    buf = setor_dir;
    if (!lba || sd_escrever_lista(&lba, &buf, 1)) return SAVE_ERRO_SD;
    return SAVE_OK;
}
