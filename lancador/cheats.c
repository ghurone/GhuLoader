/* cheats.c - lista de cheats do jogo.
 * O .CHT ja vem decodificado do PC (formato em cheats_cartao.py): o
 * console so le endereco e valor. Codigos de ROM (Game Genie) mudam a
 * imagem na carga; os de RAM (Action Replay) o vigia reescreve a cada quadro.
 * Ligado ou desligado fica no proprio arquivo (bits no setor 0). */
#include "cheats.h"
#include "tela.h"
#include "capa.h"
#include "md.h"
#include "sd.h"
#include "fat.h"
#include "jogo.h"
#include "vigia.h"
#include "util.h"

#define CHT_BYTES  4096
#define CHT_MAX    128
#define CHT_DADOS  24
#define CHT_AR     0x80      /* no byte de quantos codigos: veio de Action Replay */

enum { ROM_WORD, ROM_BYTE, RAM_WORD, RAM_BYTE };

static u16 cht[CHT_BYTES / 2] RAM_ALTA;
#define B ((u8 *)cht)
static u16 inicio[CHT_MAX];
static u16 n_cheats;
static char caminho[200];

static u32 ler_arquivo(void)
{
    FatArq a;
    if (fat_arq_abrir(&a, caminho) || a.tam > CHT_BYTES) return 0;
    return fat_arq_ler(&a, cht, a.tam) == a.tam ? a.tam : 0;
}

u16 cheats_carregar(const char *rom)
{
    u16 i, p = CHT_DADOS, n;
    u32 tam;
    n_cheats = 0;
    caminho_do_jogo(caminho, sizeof(caminho), rom, "/TECTOY/CHEATS/", ".CHT");
    memset(cht, 0, sizeof(cht));
    tam = ler_arquivo();
    if (tam < CHT_DADOS || memcmp(B, "FCHT", 4)) return 0;
    n = le16_be(B + 6);
    for (i = 0; i < n && i < CHT_MAX; i++) {
        u8 nc = B[p] & ~CHT_AR, td = B[p + 1];
        u16 fim = (u16)(p + 2 + td + (td & 1) + 6 * nc);
        if (fim > tam) break;
        inicio[i] = p;
        p = fim;
        n_cheats = i + 1;
    }
    return n_cheats;
}

u16 cheats_total(void)
{
    return n_cheats;
}

static u8 ligado(u16 i)
{
    return B[8 + (i >> 3)] & (0x80 >> (i & 7));
}

u16 cheats_ligados(void)
{
    u16 i, n = 0;
    for (i = 0; i < n_cheats; i++)
        if (ligado(i)) n++;
    return n;
}

static const char *descricao(u16 i)
{
    static char d[64];
    u8 td = B[inicio[i] + 1];
    if (td >= sizeof(d)) td = sizeof(d) - 1;
    memcpy(d, B + inicio[i] + 2, td);
    d[td] = 0;
    return d;
}

static void aplicar_rom(u8 tipo, u32 end, u16 valor)
{
    u16 w;
    if (end >= jogo.tam_jogo) return;
    if (tipo == ROM_WORD) {
        if (!(end & 1)) jogo_escrever_word(end, valor);
        return;
    }
    w = jogo_ler_word(end & ~1UL);
    w = (end & 1) ? (u16)((w & 0xFF00) | (valor & 0xFF)) : (u16)((w & 0x00FF) | (valor << 8));
    jogo_escrever_word(end & ~1UL, w);
}

u8 cheats_aplicar(void)
{
    static VigiaCodigo ram[VIGIA_MAX_CODIGOS];
    u16 i, n_ram = 0;
    for (i = 0; i < n_cheats; i++) {
        const u8 *c = B + inicio[i];
        u8 k, nc = c[0] & ~CHT_AR, td = c[1];
        if (!ligado(i)) continue;
        c += 2 + td + (td & 1);
        for (k = 0; k < nc; k++, c += 6) {
            u32 v = le32_be(c);
            u8 tipo = (u8)(v >> 24);
            u32 end = v & 0xFFFFFF;
            if (tipo <= ROM_BYTE) {
                aplicar_rom(tipo, end, le16_be(c + 4));
            } else if (n_ram < VIGIA_MAX_CODIGOS) {
                ram[n_ram].end = end;
                ram[n_ram].valor = le16_be(c + 4);
                ram[n_ram].byte = tipo == RAM_BYTE;
                n_ram++;
            }
        }
    }
    vigia_codigos(ram, n_ram);
    return n_ram > 0;
}

/* um setor por gravacao: os bits ficam no setor 0 do arquivo */
static void guardar(void)
{
    FatArq a;
    u32 lba;
    tela_posicao("Salvando");
    if (fat_arq_abrir(&a, caminho) || !(lba = fat_arq_lba(&a, 0))) return;
    sd_proteger_programa(jogo.end_menu, jogo.end_menu + JOGO_COPIA_MENU);
    sd_escrever(lba, 1, cht);
    if (!sd_voltar()) fat_montar();
}

/* -- tela: primeiro o tipo (Action Replay ou Game Genie), depois os cheats */
enum { TIPO_AR, TIPO_GG };
static const char *const nomes_tipo[] = {"Action Replay", "Game Genie"};

static u8 tipo_de(u16 i)
{
    return (B[inicio[i]] & CHT_AR) ? TIPO_AR : TIPO_GG;
}

static u16 lista[CHT_MAX];          /* cheats do tipo aberto */
static u16 n_lista;

static void montar_lista(u8 tipo)
{
    u16 i;
    n_lista = 0;
    for (i = 0; i < n_cheats; i++)
        if (tipo_de(i) == tipo) lista[n_lista++] = i;
}

static const char *valor(u16 i)
{
    return ligado(i) ? "Sim" : "Não";
}

static void linha(u16 topo, u16 k, u16 sel)
{
    if (k < n_lista)
        tela_item((u8)(k - topo), descricao(lista[k]), valor(lista[k]), k == sel, ligado(lista[k]) != 0);
    else
        tela_linha((u8)(k - topo), NULL, 0, 0);
}

static void pagina(u16 topo, u16 sel)
{
    u16 k;
    for (k = topo; k < topo + TELA_LINHAS_LISTA; k++) linha(topo, k, sel);
    tela_trilho(topo, n_lista);
}

static void posicao(u16 sel, u16 total)
{
    char t[16];
    t[0] = 0;
    str_juntar_num(t, sel + 1, sizeof(t));
    str_juntar(t, "/", sizeof(t));
    str_juntar_num(t, total, sizeof(t));
    tela_posicao(t);
}

static u8 apertou(u8 *ant, u8 *segurando)
{
    u8 p = pad_ler(), novo = p & ~*ant;
    *ant = p;
    /* segurando o direcional: repete depois de um tempo */
    if ((p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR)) && !novo) {
        if (++*segurando >= 18) {
            *segurando = 16;
            novo = p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR);
        }
    } else if (!(p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR))) {
        *segurando = 0;
    }
    return novo;
}

/* cheats de um tipo: A liga ou desliga, lado troca de pagina. 1 = mudou */
static u8 lista_tela(u8 tipo)
{
    static const char *const dicas[] = {"A", "Liga ou desliga", "B", "Voltar"};
    Rolagem rol;
    u16 sel = 0, topo = 0;
    u8 ant = 0xFF, segurando = 0, mudou = 0;
    montar_lista(tipo);
    tela_secao(nomes_tipo[tipo]);
    tela_dicas(dicas, 2);
    pagina(topo, sel);
    posicao(sel, n_lista);
    rolagem_zerar(&rol, tela_sobra(descricao(lista[sel]), valor(lista[sel]), 0));
    for (;;) {
        u16 antes = sel, c = lista[sel];
        u8 novo;
        vdp_esperar_vblank();
        novo = apertou(&ant, &segurando);
        if (!novo) {
            s16 r = rolagem_quadro(&rol);
            if (r >= 0)
                tela_linha_rolada((u8)(sel - topo), descricao(c), valor(c), 0, ligado(c) != 0, r);
            continue;
        }
        if (novo & BTN_B) return mudou;
        if ((novo & BTN_CIMA) && sel) sel--;
        if ((novo & BTN_BAIXO) && sel + 1 < n_lista) sel++;
        if (novo & BTN_ESQ) sel = sel >= TELA_LINHAS_LISTA ? sel - TELA_LINHAS_LISTA : 0;
        if (novo & BTN_DIR) sel = sel + TELA_LINHAS_LISTA < n_lista ? sel + TELA_LINHAS_LISTA : n_lista - 1;
        if (novo & BTN_A) {
            B[8 + (c >> 3)] ^= (u8)(0x80 >> (c & 7));
            mudou = 1;
            linha(topo, sel, sel);
        }
        if (sel != antes) {
            u16 t = (u16)(sel - sel % TELA_LINHAS_LISTA);
            if (t != topo) {
                topo = t;
                pagina(topo, sel);
            } else {
                linha(topo, antes, sel);
                linha(topo, sel, sel);
            }
            posicao(sel, n_lista);
        }
        rolagem_zerar(&rol, tela_sobra(descricao(lista[sel]), valor(lista[sel]), 0));
    }
}

/* "3 ligados" ou "21 cheats" */
static const char *resumo_tipo(u8 tipo, u8 *destaque)
{
    static char t[2][16];
    u16 i, total = 0, on = 0;
    for (i = 0; i < n_cheats; i++) {
        if (tipo_de(i) != tipo) continue;
        total++;
        if (ligado(i)) on++;
    }
    *destaque = on != 0;
    t[tipo][0] = 0;
    str_juntar_num(t[tipo], on ? on : total, sizeof(t[tipo]));
    str_juntar(t[tipo], on ? (on == 1 ? " ligado" : " ligados") : " cheats", sizeof(t[tipo]));
    return total ? t[tipo] : NULL;
}

static void tipos_desenhar(u8 sel, const u8 *tipos, u8 n)
{
    static const char *const expl[2][2] = {
        {"Muda a memória do jogo", "o tempo todo"},
        {"Muda o jogo ao carregar.", "Se travar, desligue."},
    };
    u8 i, destaque;
    for (i = 0; i < TELA_LINHAS_LISTA; i++) {
        if (i < n) {
            const char *v = resumo_tipo(tipos[i], &destaque);
            tela_item(i, nomes_tipo[tipos[i]], v, i == sel, destaque);
        } else if (i != 3 && i != 4) {
            tela_linha(i, NULL, 0, 0);
        }
    }
    tela_texto(3, expl[tipos[sel]][0], C_CINZA);
    tela_texto(4, expl[tipos[sel]][1], C_CINZA);
}

static void tipos_quadro(const char *nome)
{
    static const char *const sub[] = {"Cheats"};
    static const char *const dicas[] = {"A", "Abrir", "B", "Voltar"};
    tela_cabecalho(nome, sub, 1, 0xFF);
    tela_secao(NULL);
    tela_trilho(0, 0);
    tela_dicas(dicas, 2);
    tela_posicao(NULL);
}

void cheats_tela(const char *nome)
{
    u8 tipos[2], n = 0, sel = 0, ant = 0xFF, segurando = 0, mudou = 0, d;
    if (resumo_tipo(TIPO_AR, &d)) tipos[n++] = TIPO_AR;
    if (resumo_tipo(TIPO_GG, &d)) tipos[n++] = TIPO_GG;
    if (!n) return;
    tipos_quadro(nome);
    if (n == 1) {
        mudou = lista_tela(tipos[0]);
    } else {
        tipos_desenhar(sel, tipos, n);
        for (;;) {
            u8 novo;
            vdp_esperar_vblank();
            novo = apertou(&ant, &segurando);
            if (!novo) continue;
            if (novo & BTN_B) break;
            if ((novo & BTN_CIMA) && sel) sel--;
            if ((novo & BTN_BAIXO) && sel + 1 < n) sel++;
            if (novo & (BTN_A | BTN_DIR)) {
                mudou |= lista_tela(tipos[sel]);
                tipos_quadro(nome);
            }
            tipos_desenhar(sel, tipos, n);
        }
    }
    tela_secao(NULL);
    if (mudou) guardar();
}
