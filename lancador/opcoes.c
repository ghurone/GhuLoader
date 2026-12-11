/* opcoes.c - opcoes por jogo: regiao, save, cheats e os clocks (avancado) */
#include "opcoes.h"
#include "tela.h"
#include "md.h"
#include "rk2500.h"
#include "sd.h"
#include "fat.h"
#include "jogo.h"
#include "save.h"
#include "util.h"
#include "cheats.h"


static const char *const regioes[] = {"Automática", "Japão", "Américas", "Europa"};

/* regiao do cabecalho ($1F0): letras J U E ou o codigo novo em hexadecimal
 * (1 Japao, 4 Americas, 8 Europa). Com Americas na lista, fica Americas. */
static u8 regiao_cartucho(const u8 *c)
{
    u8 i, bits = 0;
    for (i = 0; i < 3; i++) {
        u8 r = c[0x1F0 + i];
        if (r == 'J') bits |= 1;
        else if (r == 'U') bits |= 4;
        else if (r == 'E') bits |= 8;
        else if (r >= '0' && r <= '9') bits |= (u8)(r - '0');
        else if (r >= 'A' && r <= 'F') bits |= (u8)(r - 'A' + 10);
    }
    if (bits & 4) return 2;
    if (bits & 8) return 3;
    if (bits & 1) return 1;
    return 2;
}

static u8 regiao_efetiva(u32 op, const u8 *c)
{
    return (op & OP_REGIAO) ? (u8)(op & OP_REGIAO) : regiao_cartucho(c);
}

u32 opcoes_do_jogo(const u8 *cabecalho)
{
    u32 op = 0;
    save_opcoes_ler(cabecalho, &op);
    return op;
}

/* Jogos que tocam voz pelo timer do YM: com periodo curto, o tique a mais do
 * RK2500 deixa a voz lenta. Valores que o Neto e a Tectoy acharam de ouvido.
 * Codigo do cartucho ($180), sem a revisao. */
static const struct { char codigo[13]; u16 fm; } fm_por_jogo[] = {
    {"MK 00001121-", 0x261A},   /* Alien Storm */
    {"GM G-4074  -", 0x261A},   /* Battletoads */
    {"GM MK-1569 -", 0x261B},   /* Comix Zone */
    {"GM G-4132  -", 0x261B},
    {"GM T-132036-", 0x261B},   /* Earthworm Jim */
    {"GM T-132056-", 0x261B},   /* Earthworm Jim 2 */
    {"GM T-49013 -", 0x261A},   /* Gaiares */
    {"GM T-48216 -", 0x261B},   /* Gauntlet IV */
    {"GM T-48123 -", 0x261B},   /* Gauntlet (Japao) */
    {"GM T-70066 -", 0x261B},   /* Global Gladiators */
    {"GM MK-1010 -", 0x261B},   /* Kid Chameleon */
    {"GM 00004052-", 0x2616},   /* OutRun */
    {"GM T-13083 -", 0x261A},   /* Side Pocket */
    {"TECTOY 2001-", 0x261A},   /* Show do Milhao 1 e 2 */
    {"GM T-081216", 0x261B},    /* Bart's Nightmare */
    {"GM G-4060  -", 0x261E},   /* Wonder Boy V */
    {"GM T-49106 -", 0x261B},   /* Vapor Trail */
};

static u16 fm_do_jogo(const u8 *c)
{
    u8 i;
    for (i = 0; i < sizeof(fm_por_jogo) / sizeof(fm_por_jogo[0]); i++) {
        const char *k = fm_por_jogo[i].codigo;
        if (!memcmp(c + 0x180, k, str_tam(k))) return fm_por_jogo[i].fm;
    }
    return FM_FIEL;
}

static void extra(u16 off, u16 valor)
{
    jogo_extras[jogo_n_extras].off = off;
    jogo_extras[jogo_n_extras].valor = valor;
    jogo_n_extras++;
}

/* -- clocks: o byte alto do registrador de cada um (docs/clocks-e-som.md).
 * 68000 $0n03 e Z80 $0n07, n de 0 a 9; o 5 e o fiel ao Mega Drive. */
#define PASSO_FIEL 5
#define YM_MIN     0x14       /* byte baixo do $B01054: clock dos timers do YM */
#define YM_MAX     0x28

static u8 passo_68k(u32 op)
{
    u8 n = (u8)((op & OP_M68K) >> 4);
    if (n) return (u8)(n - 1);
    return (op & OP_RAPIDA) ? 0 : PASSO_FIEL;       /* o "68000 rapido" de antes era $0003 */
}

/* Z80: $0n07 com n de 0 a 9, e o passo 10 e o $0008 (94%), o mais lento
 * que o Neto usa (so no Wonder Boy in Monster World) */
#define Z80_ULTIMO 10

static u16 registrador_z80(u8 p)
{
    return p < Z80_ULTIMO ? (u16)(p << 8 | 0x07) : 0x0008;
}

/* o divisor do clock em decimos: byte baixo * 10 + byte alto */
static u16 divisor_z80(u8 p)
{
    return p < Z80_ULTIMO ? (u16)(70 + p) : 80;
}

static u8 passo_z80(u32 op)
{
    u8 n = (u8)((op & OP_Z80) >> 8);
    return n ? (u8)(n - 1) : PASSO_FIEL;
}

/* o escolhido, ou o do jogo (lista de voz ou $1F) */
static u8 timer_ym(u32 op, const u8 *c)
{
    u8 t = (u8)((op & OP_YM) >> 12);
    return t ? t : (u8)fm_do_jogo(c);
}

static u32 com_campo(u32 op, u32 campo, u8 desloc, u8 valor)
{
    return (op & ~campo) | ((u32)valor << desloc);
}

void opcoes_aplicar(u32 op, const u8 *c)
{
    u8 r = regiao_efetiva(op, c), p;
    u16 fm = (u16)((FM_FIEL & 0xFF00) | timer_ym(op, c));
    jogo_n_extras = 0;
    /* $B0100C bit 2: PAL (50 Hz); $B0101E bit 2: Japao. O bit 0 do $B0101E
     * ligado (padrao do firmware) quase desliga o DMA fill do VDP, que o
     * Contra: Hard Corps usa no scroll do fundo. Zerado e igual ao original. */
    extra(0x100C, (u16)((RK_REGION_A & ~4) | (r == 3 ? 4 : 0)));
    extra(0x101E, (u16)((RK_REGION_B & ~5) | (r == 1 ? 4 : 0)));
    if (r == 3) {
        /* video PAL de 50 Hz, com os valores da Tectoy (Video_ConfigurarTV) */
        extra(0x1000, 0x04A6);
        extra(0x1006, 0x0020);
        extra(0x1018, 0x0035);
        extra(0x1008, 0xFF1D);
        extra(0x101A, 0x012C);
    }
    p = passo_68k(op);
    if (p != PASSO_FIEL) extra(0x001A, (u16)(p << 8 | 0x03));
    p = passo_z80(op);
    if (p != PASSO_FIEL) extra(0x0012, registrador_z80(p));
    if (fm != FM_FIEL) extra(0x1054, fm);
}

/* -- textos */
static char buf[32];

/* Porcentagem do original pela formula do registrador, com o valor fiel a
 * 100% (medido: $0503 da 100,1%, $0003 117,2%, $0803 92,2%). Os MHz saem
 * dela e do clock original: 7,67 MHz x 35 = 26845, 3,58 MHz x 75 = 26850. */
static u16 pct_68k(u8 p) { return (u16)((3500 + (30 + p) / 2) / (30 + p)); }
static u16 pct_z80(u8 p) { return (u16)((7500 + divisor_z80(p) / 2) / divisor_z80(p)); }
static u16 pct_ym(u8 t)  { return (u16)((3100 + t / 2) / t); }

static const char *porcento(u16 v)
{
    buf[0] = 0;
    str_juntar_num(buf, v, sizeof(buf));
    str_juntar(buf, "%", sizeof(buf));
    return buf;
}

/* "7,71 MHz (0503)": centesimos de MHz e o valor do registrador (a fonte
 * do menu nao tem "$"); sem MHz, "Valor 261F" */
static void mhz_e_registrador(u16 centesimos, u16 reg)
{
    static const char dig[] = "0123456789ABCDEF";
    char h[5] = {dig[reg >> 12 & 15], dig[reg >> 8 & 15], dig[reg >> 4 & 15], dig[reg & 15], 0};
    if (!centesimos) {
        str_copiar(buf, "Valor ", sizeof(buf));
        str_juntar(buf, h, sizeof(buf));
        return;
    }
    buf[0] = 0;
    str_juntar_num(buf, centesimos / 100, sizeof(buf));
    str_juntar(buf, centesimos % 100 < 10 ? ",0" : ",", sizeof(buf));
    str_juntar_num(buf, centesimos % 100, sizeof(buf));
    str_juntar(buf, " MHz (", sizeof(buf));
    str_juntar(buf, h, sizeof(buf));
    str_juntar(buf, ")", sizeof(buf));
}

static const char *valor_cheats(void)
{
    u16 n = cheats_ligados();
    if (!cheats_total()) return "Nenhum";
    if (!n) return "Desligados";
    buf[0] = 0;
    str_juntar_num(buf, n, sizeof(buf));
    str_juntar(buf, n == 1 ? " ligado" : " ligados", sizeof(buf));
    return buf;
}

/* -- tela de opcoes: Regiao, Save, Cheats e Avancado */
enum { O_REGIAO, O_SAVE, O_CHEATS, O_AVANCADO, N_OPCOES };

static u8 eh_item(u8 i)
{
    return i == O_CHEATS || i == O_AVANCADO;
}

static const char *valor(u8 i, u32 op)
{
    if (i == O_REGIAO) return regioes[op & OP_REGIAO];
    if (i == O_SAVE) return (op & OP_SEM_SAVE) ? "Desligado" : "Ligado";
    if (i == O_AVANCADO) return (op & OP_AVANCADO) ? "Mudado" : "Padrão";
    return valor_cheats();
}

static u8 fora_do_padrao(u8 i, u32 op)
{
    if (i == O_REGIAO) return (op & OP_REGIAO) != 0;
    if (i == O_SAVE) return (op & OP_SEM_SAVE) != 0;
    if (i == O_AVANCADO) return (op & OP_AVANCADO) != 0;
    return cheats_ligados() != 0;
}

static void explicar(u8 sel, u32 op, const u8 *c)
{
    const char *l1 = "", *l2 = "";
    if (sel == O_REGIAO) {
        if (!(op & OP_REGIAO)) {
            str_copiar(buf, "No cartucho: ", sizeof(buf));
            str_juntar(buf, regioes[regiao_cartucho(c)], sizeof(buf));
            l1 = buf;
        }
        l2 = regiao_efetiva(op, c) == 3 ? "Europa roda a 50 Hz" : "Roda a 60 Hz";
    } else if (sel == O_SAVE) {
        l1 = (op & OP_SEM_SAVE) ? "O jogo não salva no cartão" : "Grava no cartão sempre";
        l2 = (op & OP_SEM_SAVE) ? "" : "que o jogo salvar";
    } else if (sel == O_AVANCADO) {
        l1 = "Os clocks deste jogo";
        l2 = "Aperte A para mudar";
    } else if (!cheats_total()) {
        l1 = "Nenhum cheat no cartão";
        l2 = "para este jogo";
    } else {
        str_copiar(buf, "Lista com ", sizeof(buf));
        str_juntar_num(buf, cheats_total(), sizeof(buf));
        str_juntar(buf, " cheats", sizeof(buf));
        l1 = buf;
        l2 = "Aperte A para abrir";
    }
    tela_texto(5, l1, C_CINZA);
    tela_texto(6, l2, C_CINZA);
}

static void desenhar(u8 sel, u32 op, const u8 *c)
{
    static const char *const rotulos[N_OPCOES] = {"Região", "Save", "Cheats", "Avançado"};
    u8 i;
    for (i = 0; i < N_OPCOES; i++) {
        if (eh_item(i)) tela_item(i, rotulos[i], valor(i, op), i == sel, fora_do_padrao(i, op));
        else tela_opcao(i, rotulos[i], valor(i, op), i == sel, fora_do_padrao(i, op));
    }
    explicar(sel, op, c);
}

static u32 mudar(u8 sel, u32 op, s8 passo)
{
    if (sel == O_REGIAO) return (op & ~OP_REGIAO) | (u32)((op + (u32)passo) & OP_REGIAO);
    if (sel == O_SAVE) return op ^ OP_SEM_SAVE;
    return op;
}

/* -- opcoes avancadas: os clocks que o Neto mudava por jogo */
enum { A_68K, A_Z80, A_YM, A_PADRAO, N_AVANCADO };

static const char *valor_avancado(u8 i, u32 op, const u8 *c)
{
    if (i == A_68K) return porcento(pct_68k(passo_68k(op)));
    if (i == A_Z80) return porcento(pct_z80(passo_z80(op)));
    if (i == A_YM) return (op & OP_YM) ? porcento(pct_ym(timer_ym(op, c))) : "Auto";
    return "";
}

static u8 avancado_fora(u8 i, u32 op)
{
    if (i == A_68K) return passo_68k(op) != PASSO_FIEL;
    if (i == A_Z80) return passo_z80(op) != PASSO_FIEL;
    if (i == A_YM) return (op & OP_YM) != 0;
    return 0;
}

static void explicar_avancado(u8 sel, u32 op, const u8 *c)
{
    const char *l2 = "";
    u8 p, t;
    if (sel == A_68K) {
        p = passo_68k(op);
        mhz_e_registrador((u16)(26845 / (30 + p)), (u16)(p << 8 | 0x03));
        l2 = p == PASSO_FIEL ? "Igual a um Mega Drive" : p == 0 ? "O padrão do Neto" :
             p == 8 ? "O padrão da Tectoy" : p < PASSO_FIEL ? "Menos lentidão" : "Mais lento que o original";
    } else if (sel == A_Z80) {
        p = passo_z80(op);
        mhz_e_registrador((u16)(26850 / divisor_z80(p)), registrador_z80(p));
        l2 = p == PASSO_FIEL ? "Igual a um Mega Drive" : p == 6 ? "O padrão da Tectoy e do Neto" :
             p == Z80_ULTIMO ? "O mais lento do Neto" :
             "Muda o ritmo do som";
    } else if (sel == A_YM) {
        t = timer_ym(op, c);
        mhz_e_registrador(0, (u16)((FM_FIEL & 0xFF00) | t));
        if (!(op & OP_YM)) l2 = fm_do_jogo(c) != FM_FIEL ? "Acerto de voz deste jogo" : "Ritmo certo das músicas";
        else l2 = t < 0x1F ? "Voz e música mais rápidas" : t > 0x1F ? "Voz e música mais lentas" :
                  "Ritmo certo das músicas";
    } else {
        str_copiar(buf, "Os três voltam ao padrão", sizeof(buf));
    }
    tela_texto(5, buf, C_CINZA);
    tela_texto(6, l2, C_CINZA);
}

/* passo +1 (direita) = mais rapido */
static u32 mudar_avancado(u8 sel, u32 op, s8 passo, const u8 *c)
{
    s16 v;
    if (sel == A_68K || sel == A_Z80) {
        v = (s16)((sel == A_68K ? passo_68k(op) : passo_z80(op)) - passo);
        if (v < 0 || v > (sel == A_68K ? 9 : Z80_ULTIMO)) return op;
        if (sel == A_68K) return com_campo(op & ~OP_RAPIDA, OP_M68K, 4, v == PASSO_FIEL ? 0 : (u8)(v + 1));
        return com_campo(op, OP_Z80, 8, v == PASSO_FIEL ? 0 : (u8)(v + 1));
    }
    if (sel == A_YM) {
        v = (s16)(timer_ym(op, c) - passo);
        if (v < YM_MIN || v > YM_MAX) return op;
        return com_campo(op, OP_YM, 12, v == (u8)fm_do_jogo(c) ? 0 : (u8)v);
    }
    return op;
}

static u32 avancado_tela(const char *nome, u32 op, const u8 *c)
{
    static const char *const rotulos[N_AVANCADO] = {"68000", "Z80", "Timers do YM", "Voltar ao padrão"};
    static const char *const sub[] = {"Opções avançadas"};
    static const char *const voltar[] = {"B", "Voltar"};
    static const char *const restaurar[] = {"A", "Restaurar", "B", "Voltar"};
    u8 sel = 0, ant = 0xFF, i;
    tela_cabecalho(nome, sub, 1, 0xFF);
    for (i = N_AVANCADO; i < TELA_LINHAS_LISTA; i++) tela_linha(i, NULL, 0, 0);
    tela_trilho(0, 0);
    tela_secao(NULL);
    tela_posicao(NULL);
    for (;;) {
        u8 p, novo;
        for (i = 0; i < N_AVANCADO; i++) {
            if (i == A_PADRAO) tela_item(i, rotulos[i], "", i == sel, 0);
            else tela_opcao(i, rotulos[i], valor_avancado(i, op, c), i == sel, avancado_fora(i, op));
        }
        explicar_avancado(sel, op, c);
        tela_dicas(sel == A_PADRAO ? restaurar : voltar, sel == A_PADRAO ? 2 : 1);
        do {
            vdp_esperar_vblank();
            p = pad_ler();
            novo = p & ~ant;
            ant = p;
        } while (!novo);
        if ((novo & BTN_CIMA) && sel > 0) sel--;
        else if ((novo & BTN_BAIXO) && sel + 1 < N_AVANCADO) sel++;
        else if (novo & BTN_ESQ) op = mudar_avancado(sel, op, -1, c);
        else if (novo & BTN_DIR) op = mudar_avancado(sel, op, 1, c);
        else if (sel == A_PADRAO && (novo & BTN_A)) op &= ~OP_AVANCADO;
        else if (novo & BTN_B) return op;
    }
}

/* grava so se mudou; depois de gravar o cartao precisa ser reiniciado */
static void guardar(const u8 *c, u32 op, u32 antes)
{
    if (op == antes) return;
    tela_texto(5, "Salvando as opções...", C_PRETO);
    tela_texto(6, "", C_CINZA);
    sd_proteger_programa(jogo.end_menu, jogo.end_menu + JOGO_COPIA_MENU);
    save_opcoes_gravar(c, op);
    if (!sd_voltar()) fat_montar();
}

/* nas linhas de cheats e avancado o A abre a tela; nas outras, joga */
static void dicas(u8 sel)
{
    static const char *const jogar[] = {"A", "Jogar", "B", "Voltar"};
    static const char *const abrir[] = {"A", "Abrir", "B", "Voltar"};
    tela_dicas((sel == O_CHEATS && cheats_total()) || sel == O_AVANCADO ? abrir : jogar, 2);
}

static void quadro(const char *nome, u8 sel)
{
    static const char *const sub[] = {"Opções deste jogo"};
    u8 i;
    tela_cabecalho(nome, sub, 1, 0xFF);
    for (i = N_OPCOES; i < TELA_LINHAS_LISTA; i++) tela_linha(i, NULL, 0, 0);
    tela_trilho(0, 0);
    tela_secao(NULL);
    dicas(sel);
    tela_posicao(NULL);
}

u8 opcoes_tela(const char *nome, const u8 *c)
{
    u32 antes = opcoes_do_jogo(c), op = antes;
    u8 sel = 0, ant = 0xFF;
    quadro(nome, sel);
    desenhar(sel, op, c);
    for (;;) {
        u8 p, novo, era = sel;
        vdp_esperar_vblank();
        p = pad_ler();
        novo = p & ~ant;
        ant = p;
        if (!novo) continue;
        if ((novo & BTN_CIMA) && sel > 0) sel--;
        else if ((novo & BTN_BAIXO) && sel + 1 < N_OPCOES) sel++;
        else if (sel == O_CHEATS && (novo & (BTN_A | BTN_DIR))) {
            if (!cheats_total()) continue;
            cheats_tela(nome);
            quadro(nome, sel);
        } else if (sel == O_AVANCADO && (novo & (BTN_A | BTN_DIR))) {
            op = avancado_tela(nome, op, c);
            ant = 0xFF;
            quadro(nome, sel);
        }
        else if (novo & BTN_ESQ) op = mudar(sel, op, -1);
        else if (novo & BTN_DIR) op = mudar(sel, op, 1);
        else if (novo & (BTN_A | BTN_START)) {
            guardar(c, op, antes);
            return 1;
        } else if (novo & BTN_B) {
            guardar(c, op, antes);
            return 0;
        } else {
            continue;
        }
        if (eh_item(sel) != eh_item(era)) dicas(sel);
        desenhar(sel, op, c);
    }
}
