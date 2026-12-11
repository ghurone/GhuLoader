/* vigia.c - save no cartao durante o jogo.
 * O vblank do jogo passa por residente.s. Quando a SRAM para de mudar, ele
 * guarda a RAM do jogo, mapeia o lancador e entra em _vigia_entrada: o
 * lancador grava com o mesmo save_gravar do Reset e devolve o console. */
#include "vigia.h"
#include "rk2500.h"
#include "md.h"
#include "sd.h"
#include "fat.h"
#include "jogo.h"
#include "save.h"
#include "patches.h"
#include "util.h"

#define VIGIA_DADOS   0x4F1000UL      /* mesmos valores de residente.s */
#define VIGIA_MAGICA  0x524B5647UL    /* "RKVG" */
#define SALTO_RAM     0xFF70C4UL

typedef struct {
    u16 sujo, quietos;
    u32 original;        /* vblank do jogo */
    u32 sp;
    u32 end_menu;
    u32 entrada;
    u32 magica;
    u16 n_codigos, livre;
    VigiaCodigo codigos[VIGIA_MAX_CODIGOS];
    u32 soma_ini, soma_fim, soma_pos, soma_acum, soma_ant, soma_grav;
    u16 banco, banco_longs;
} VigiaDados;                      /* offsets em residente.s */

static u32 soma_ini, soma_fim;      /* pedidos para o proximo vigia_ligar */
static u16 banco_longs;

static VigiaCodigo novos[VIGIA_MAX_CODIGOS];
static u16 n_novos = 0xFFFF;         /* 0xFFFF: manter os que estao no jogo */

/* a mesma soma do residente.s: word somada na metade baixa, depois rol 1 */
static u32 somar(u32 ini, u32 fim)
{
    static u16 buf[256];
    u32 s = 0, end;
    for (end = ini; end < fim; end += sizeof(buf)) {
        u16 n = (u16)(min_u32(fim - end, sizeof(buf)) / 2), k;
        sdram_ler(jogo.end_jogo + end, buf, (u32)n * 2);
        for (k = 0; k < n; k++) {
            s = (s & 0xFFFF0000UL) | ((s + buf[k]) & 0xFFFF);
            s = (s << 1) | (s >> 31);
        }
    }
    return s;
}

void vigia_somar_sram(u32 ini, u32 fim)
{
    soma_ini = ini;
    soma_fim = fim;
}

void vigia_banco(u32 fim)
{
    banco_longs = (u16)((fim - 0x200000UL) / 4);
}

static void ler_dados(VigiaDados *d)
{
    sdram_ler(jogo.end_jogo + VIGIA_DADOS, d, sizeof(*d));
}

/* save_desvio_sram de acordo com onde a SRAM esta agora */
void vigia_onde_sram(void)
{
    VigiaDados d;
    ler_dados(&d);
    save_desvio_sram = 0;
    if (d.magica == VIGIA_MAGICA && d.banco_longs && !d.banco) save_desvio_sram = BANCO_DESVIO;
}

/* no Reset: o jogo recomeca com a ROM no lugar */
void vigia_banco_desfazer(void)
{
    static u32 a[64], b[64];
    VigiaDados d;
    u32 k, n;
    if (!vigia_no_jogo()) return;
    ler_dados(&d);
    if (d.magica != VIGIA_MAGICA || !d.banco_longs || !d.banco) return;
    n = (u32)d.banco_longs * 4;
    for (k = 0; k < n; k += sizeof(a)) {
        u32 t = min_u32(n - k, sizeof(a));
        sdram_ler(jogo.end_jogo + 0x200000UL + k, a, t);
        sdram_ler(jogo.end_jogo + BANCO_GUARDA + k, b, t);
        sdram_escrever(jogo.end_jogo + 0x200000UL + k, b, t);
        sdram_escrever(jogo.end_jogo + BANCO_GUARDA + k, a, t);
    }
    d.banco = 0;
    sdram_escrever(jogo.end_jogo + VIGIA_DADOS, &d, sizeof(d));
}

void vigia_codigos(const VigiaCodigo *c, u16 n)
{
    n_novos = n < VIGIA_MAX_CODIGOS ? n : VIGIA_MAX_CODIGOS;
    memcpy(novos, c, n_novos * sizeof(VigiaCodigo));
}

extern char linha_a_ini[], vigia_vblank[], vigia_volta[];
extern char salto_volta_ini[], salto_volta_fim[];
void _vigia_entrada(void);

__asm__(
"	.text\n"
"	.globl	_vigia_entrada\n"
"_vigia_entrada:\n"
"	move.w	#0x2700, %sr\n"
"	movea.l	#_pilha_topo, %sp\n"
"	jsr	_iniciar_memoria\n"
"	jsr	vigia_guardar\n"
"1:	bra.s	1b\n");

/* endereco de um rotulo de residente.s no espaco do jogo */
static u32 no_jogo(const char *rotulo)
{
    return LINHA_A_END + (u32)(rotulo - linha_a_ini);
}

static u32 vetor_vblank(void)
{
    return ((u32)jogo_ler_word(0x78) << 16) | jogo_ler_word(0x7A);
}

u8 vigia_ligar(void)
{
    VigiaDados d;
    u32 gancho = no_jogo(vigia_vblank), vetor = vetor_vblank();
    sdram_ler(jogo.end_jogo + VIGIA_DADOS, &d, sizeof(d));
    if (vetor != gancho) {
        memset(&d, 0, sizeof(d));
        d.original = vetor;
        if (soma_fim) {
            d.soma_ini = d.soma_pos = soma_ini;
            d.soma_fim = soma_fim;
            d.soma_grav = somar(soma_ini, soma_fim);
        }
        d.banco_longs = banco_longs;
    } else if (d.magica != VIGIA_MAGICA) {
        return 0;
    }
    soma_fim = 0;
    banco_longs = 0;
    d.magica = VIGIA_MAGICA;
    d.sujo = d.quietos = 0;
    d.end_menu = jogo.end_menu;
    d.entrada = (u32)_vigia_entrada;
    if (n_novos != 0xFFFF) {
        d.n_codigos = n_novos;
        memcpy(d.codigos, novos, sizeof(novos));
        n_novos = 0xFFFF;
    }
    residente_instalar();
    sdram_escrever(jogo.end_jogo + VIGIA_DADOS, &d, sizeof(d));
    if (vetor != gancho) {
        jogo_escrever_word(0x78, (u16)(gancho >> 16));
        jogo_escrever_word(0x7A, (u16)gancho);
    }
    return 1;
}

u8 vigia_no_jogo(void)
{
    return vetor_vblank() == no_jogo(vigia_vblank);
}

u8 vigia_pendente(void)
{
    VigiaDados d;
    if (!vigia_no_jogo()) return 0;
    sdram_ler(jogo.end_jogo + VIGIA_DADOS, &d, sizeof(d));
    return d.magica == VIGIA_MAGICA && d.sujo;
}

/* O Z80 fica parado durante o save e a ultima nota ficaria soando:
 * solta as teclas do FM e zera o volume do PSG. O driver do jogo toca
 * a proxima nota normalmente. */
static u8 silenciar(void)
{
    static const u8 canais[] = {0, 1, 2, 4, 5, 6};
    u8 i, rodava = (Z80_BUSREQ & 0x0100) ? 1 : 0;
    u16 t;
    z80_pedir_barramento();
    for (i = 0; i < sizeof(canais); i++) {
        t = 1000;
        while ((YM_STATUS & 0x80) && --t) ;
        YM_ENDERECO = 0x28;
        YM_DADO = canais[i];
    }
    psg_silenciar();
    return rodava;
}

/* a soma da SRAM recomeca do que acabou de ir para o cartao: senao a
 * proxima volta veria a mudanca e gravaria de novo */
static void soma_gravada(void)
{
    VigiaDados d;
    ler_dados(&d);
    if (!d.soma_fim) return;
    d.soma_grav = d.soma_ant = somar(d.soma_ini, d.soma_fim);
    d.soma_pos = d.soma_ini;
    d.soma_acum = 0;
    sdram_escrever(jogo.end_jogo + VIGIA_DADOS, &d, sizeof(d));
}

/* entrada pelo residente.s, no meio do jogo. A RAM do jogo ja esta salva;
 * o VDP e o Z80 sao do jogo e ficam como estao. */
void vigia_guardar(void)
{
    void (*volta)(u32, u32) = (void (*)(u32, u32))SALTO_RAM;
    u16 clk;
    u8 gravou, z80_rodava;
    rk_sys_mode(0x0017);
    z80_rodava = silenciar();
    clk = RK_M68K_CLK;
    depuracao_etapa = "VIGIA: SALVAR";
    jogo_preparar();
    if (jogo_retorno() && !sd_iniciar() && !fat_montar()) {
        vigia_onde_sram();
        sd_proteger_programa(jogo.end_menu, jogo.end_menu + JOGO_COPIA_MENU);
        if (save_gravar(&gravou) == SAVE_OK) soma_gravada();
    }
    RK_M68K_CLK = clk;
    if (z80_rodava) Z80_BUSREQ = 0x0000;
    memcpy((void *)SALTO_RAM, salto_volta_ini, (u32)(salto_volta_fim - salto_volta_ini));
    volta(jogo.end_jogo, no_jogo(vigia_volta));
}
