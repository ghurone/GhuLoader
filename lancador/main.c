/* lancador - menu de jogos do Mega Drive 2017 (tema Caixa, fonte Fita).
 *   A abre a pasta ou joga     B volta uma pasta     C opcoes do jogo
 * Reset durante um jogo reinicia o jogo; o save vai para o cartao quando
 * o jogo salva (vigia.c). */
#include "md.h"
#include "rk2500.h"
#include "util.h"
#include "sd.h"
#include "fat.h"
#include "jogo.h"
#include "save.h"
#include "patches.h"
#include "tela.h"
#include "capa.h"
#include "texto.h"
#include "opcoes.h"
#include "vigia.h"
#include "cheats.h"
#include "bandeiras.h"

#define MAX_ITENS 250           /* cabe em ram_alta; ordenar() usa indice de 8 bits */
#define ESPERA_CAPA 10          /* quadros parado antes de ler capa e cabecalho */

typedef struct {
    char nome[FAT_NOME_MAX];    /* nome do arquivo */
    u8   pasta;
} Item;

static Item itens[MAX_ITENS] RAM_ALTA;
static u16  n_itens, cursor, topo;
static char caminho[160] = "/TECTOY/ROM";
static char raiz[160] = "/TECTOY/ROM";       /* B nao sobe alem daqui */
static Rolagem rolagem;
static char nome_tela[FAT_NOME_MAX];

/* -- nomes */
static u8 eh_romano(const char *p, u8 n)
{
    u8 i;
    for (i = 0; i < n; i++)
        if (p[i] != 'I' && p[i] != 'V' && p[i] != 'X') return 0;
    return 1;
}

/* "SONIC  3.BIN" -> "Sonic 3": tira a extensao, as marcas entre () e []
 * (a regiao vira bandeira no cabecalho) e espacos repetidos; nome todo em
 * maiusculas vira palavras com inicial maiuscula (menos I, II, III) */
static void nome_bonito(char *d, const char *s, u16 max)
{
    u16 n = str_tam(s), i, j = 0;
    u8 maiusculas = 1, inicio = 1;
    while (n && s[n - 1] != '.') n--;
    n = n ? n - 1 : str_tam(s);
    for (i = 0; i < n; i++) {
        if (s[i] == '(' || s[i] == '[')
            while (i < n && s[i] != ')' && s[i] != ']') i++;
        else if (s[i] >= 'a' && s[i] <= 'z') maiusculas = 0;
    }
    for (i = 0; i < n && j + 1 < max; i++) {
        char c = s[i] == '_' ? ' ' : s[i];
        if (c == '(' || c == '[') {
            char fecha = c == '(' ? ')' : ']';
            while (i < n && s[i] != fecha) i++;
            inicio = 1;
            continue;
        }
        if (c == ' ') {
            if (j && d[j - 1] != ' ') d[j++] = ' ';
            inicio = 1;
            continue;
        }
        if (maiusculas && c >= 'A' && c <= 'Z' && !inicio) {
            u16 k = i;
            while (k > 0 && s[k - 1] != ' ') k--;
            {
                u16 fim = i;
                while (fim < n && s[fim] != ' ') fim++;
                if (!eh_romano(s + k, (u8)(fim - k))) c = (char)(c + 32);
            }
        }
        d[j++] = c;
        inicio = 0;
    }
    while (j && d[j - 1] == ' ') j--;
    d[j] = 0;
    if (!j) str_copiar(d, s, max);        /* o nome era so marcas */
}

static void caminho_do_item(char *d, u16 max, const Item *it)
{
    str_copiar(d, caminho, max);
    caminho_juntar(d, it->nome, max);
}

static u8 na_raiz(void)
{
    return str_igual_sem_caixa(caminho, raiz);
}

static const char *nome_pasta(void)
{
    u16 n = str_tam(caminho);
    while (n && caminho[n - 1] != '/') n--;
    return caminho + n;
}

/* -- informacoes do cabecalho da ROM: de onde e, ano e se salva */
static u8 info_bandeiras[3], info_n_bandeiras;
static char info_ano[5];
static u8 info_save;
static u8 cab_atual[0x200];          /* cabecalho do jogo selecionado */
static u16 cab_de = 0xFFFF;          /* item a que cab_atual pertence */

static void info_ler(const u8 *c, const char *arquivo)
{
    /* $110 "(C)SEGA 1994.JAN": o ano fica em $118 */
    u32 ini, tam;
    memcpy(info_ano, c + 0x118, 4);
    info_ano[4] = 0;
    if (info_ano[0] < '1' || info_ano[0] > '2') info_ano[0] = 0;
    info_n_bandeiras = bandeiras_do_jogo(arquivo, c, info_bandeiras, sizeof(info_bandeiras));
    info_save = save_info(c, &ini, &tam);
}

/* -- desenho */
static void desenhar_cabecalho(u8 com_info)
{
    const char *partes[3];
    u8 n = 0;
    const Item *it = &itens[cursor];
    if (!n_itens) {
        tela_cabecalho(na_raiz() ? "Jogos" : nome_pasta(), NULL, 0, 0xFF);
        return;
    }
    nome_bonito(nome_tela, it->nome, sizeof(nome_tela));
    if (it->pasta && na_raiz()) {
        /* comeco: o titulo e a biblioteca, nao a pasta escolhida */
        static char pastas[16], jogos[16];
        u16 k, n_pastas = 0;
        str_copiar(nome_tela, it->nome, sizeof(nome_tela));
        for (k = 0; k < n_itens; k++) n_pastas += itens[k].pasta;
        pastas[0] = jogos[0] = 0;
        str_juntar_num(pastas, n_pastas, sizeof(pastas));
        str_juntar(pastas, n_pastas == 1 ? " pasta" : " pastas", sizeof(pastas));
        partes[n++] = pastas;
        if (n_itens > n_pastas) {
            str_juntar_num(jogos, n_itens - n_pastas, sizeof(jogos));
            str_juntar(jogos, n_itens - n_pastas == 1 ? " jogo" : " jogos", sizeof(jogos));
            partes[n++] = jogos;
        }
        tela_cabecalho("Jogos", partes, n, 0xFF);
        return;
    }
    if (it->pasta) {
        str_copiar(nome_tela, it->nome, sizeof(nome_tela));
        partes[n++] = "Pasta";
    } else if (com_info) {
        tela_cabecalho_jogo(nome_tela, info_bandeiras, info_n_bandeiras, info_ano, info_save);
        return;
    }
    tela_cabecalho(nome_tela, partes, n, 0xFF);
}

/* os botoes so mudam quando o item passa de pasta para jogo ou volta */
static u8 dicas_de_pasta = 0xFF;

static void desenhar_rodape(void)
{
    static const char *const jogo[] = {"A", "Jogar", "B", "Voltar", "C", "Opções"};
    static const char *const pasta[] = {"A", "Abrir", "B", "Voltar"};
    static const char *const jogo_raiz[] = {"A", "Jogar", "C", "Opções"};
    static const char *const pasta_raiz[] = {"A", "Abrir"};
    char dir[40];
    u8 eh_pasta = n_itens && itens[cursor].pasta, tipo = (u8)(eh_pasta | na_raiz() << 1);
    /* "13/15": a pasta fica acima da lista (tela_pasta) */
    dir[0] = 0;
    if (n_itens) {
        str_juntar_num(dir, cursor + 1, sizeof(dir));
        str_juntar(dir, "/", sizeof(dir));
        str_juntar_num(dir, n_itens, sizeof(dir));
    }
    if (tipo != dicas_de_pasta) {
        if (na_raiz()) tela_dicas(eh_pasta ? pasta_raiz : jogo_raiz, eh_pasta ? 1 : 2);
        else tela_dicas(eh_pasta ? pasta : jogo, eh_pasta ? 2 : 3);
        dicas_de_pasta = tipo;
    }
    tela_posicao(dir);
}

/* nome do item como aparece na lista */
static void nome_na_lista(char *d, u16 k)
{
    if (itens[k].pasta) str_copiar(d, itens[k].nome, FAT_NOME_MAX);
    else nome_bonito(d, itens[k].nome, FAT_NOME_MAX);
}

static void desenhar_lista(void)
{
    u8 i;
    for (i = 0; i < TELA_LINHAS_LISTA; i++) {
        u16 k = topo + i;
        char nome[FAT_NOME_MAX];
        if (k >= n_itens) {
            tela_linha(i, i == 0 && !n_itens ? "Nenhum jogo nesta pasta" : NULL, 0, 0);
            continue;
        }
        nome_na_lista(nome, k);
        tela_linha(i, nome, k == cursor, itens[k].pasta);
    }
    tela_trilho(topo, n_itens);
}

static void desenhar_linha(u16 k)
{
    char nome[FAT_NOME_MAX];
    if (k < topo || k >= topo + TELA_LINHAS_LISTA || k >= n_itens) return;
    nome_na_lista(nome, k);
    tela_linha((u8)(k - topo), nome, k == cursor, itens[k].pasta);
}

/* nome comprido do item escolhido rola ate o fim */
static void rolagem_do_cursor(void)
{
    char nome[FAT_NOME_MAX];
    if (!n_itens) {
        rolagem_zerar(&rolagem, 0);
        return;
    }
    nome_na_lista(nome, cursor);
    rolagem_zerar(&rolagem, tela_sobra(nome, NULL, itens[cursor].pasta));
}

static void rolar(void)
{
    char nome[FAT_NOME_MAX];
    s16 r = rolagem_quadro(&rolagem);
    if (r < 0) return;
    nome_na_lista(nome, cursor);
    tela_linha_rolada((u8)(cursor - topo), nome, NULL, itens[cursor].pasta, 0, r);
}

/* capa e cabecalho do item atual: le do cartao depois de parar no item */
static void detalhes(void)
{
    char cam[200];
    const Item *it = &itens[cursor];
    if (!n_itens) {
        capa_vazia(nome_pasta());
        return;
    }
    caminho_do_item(cam, sizeof(cam), it);
    if (!it->pasta) {
        memset(cab_atual, 0, sizeof(cab_atual));
        if (!jogo_ler_cabecalho(cam, (u8 *)jogo_bloco) &&
            !memcmp((const u8 *)jogo_bloco + 0x100, "SEGA", 4))
            memcpy(cab_atual, jogo_bloco, sizeof(cab_atual));
        info_ler(cab_atual, it->nome);
        cab_de = cursor;
    }
    desenhar_cabecalho(1);
    if (it->pasta) capa_vazia(nome_tela);
    else capa_do_jogo(cam, nome_tela);
}

/* -- pastas */
static u8 vem_antes(const Item *a, const Item *b)
{
    if (a->pasta != b->pasta) return a->pasta > b->pasta;
    return str_comparar_sem_caixa(a->nome, b->nome) < 0;
}

/* ordena indices e depois poe cada item no lugar uma vez: trocar os itens
 * inteiros (65 bytes) a cada comparacao levava quase um segundo numa pasta
 * grande fora de ordem */
static void ordenar(void)
{
    static const u8 passos[] = {132, 57, 23, 10, 4, 1};
    static u8 ordem[MAX_ITENS], feito[MAX_ITENS];
    u16 i, j, p;
    Item t;
    for (i = 0; i < n_itens; i++) ordem[i] = (u8)i;
    for (p = 0; p < sizeof(passos); p++) {
        u16 h = passos[p];
        for (i = h; i < n_itens; i++) {
            u8 v = ordem[i];
            for (j = i; j >= h && vem_antes(&itens[v], &itens[ordem[j - h]]); j -= h)
                ordem[j] = ordem[j - h];
            ordem[j] = v;
        }
    }
    memset(feito, 0, n_itens);
    for (i = 0; i < n_itens; i++) {
        if (feito[i] || ordem[i] == i) continue;
        t = itens[i];
        for (j = i;;) {
            u16 k = ordem[j];
            feito[j] = 1;
            if (k == i) {
                itens[j] = t;
                break;
            }
            itens[j] = itens[k];
            j = k;
        }
    }
}

static u8 eh_rom(const char *nome)
{
    return str_termina_com(nome, ".BIN") || str_termina_com(nome, ".MD") ||
           str_termina_com(nome, ".GEN") || str_termina_com(nome, ".SMD");
}

static void carregar_pasta(void)
{
    FatDir d;
    FatEntrada e;
    n_itens = cursor = topo = 0;
    if (!fat_dir_abrir(&d, caminho))
        while (n_itens < MAX_ITENS && fat_dir_ler(&d, &e)) {
            Item *it = &itens[n_itens];
            if (e.atr & 0x06) continue;                 /* oculto ou sistema */
            it->pasta = (e.atr & FAT_ATR_PASTA) ? 1 : 0;
            if (!it->pasta && !eh_rom(e.nome)) continue;
            str_copiar(it->nome, e.nome, FAT_NOME_MAX);
            n_itens++;
        }
    ordenar();
}

/* caminho a partir da raiz ("ROM1", "HACKS/RPG"); na raiz, nada */
static void desenhar_pasta(void)
{
    const char *rel = caminho + str_tam(raiz);
    while (*rel == '/') rel++;
    tela_pasta(*rel ? rel : NULL);
}

static void abrir_tela_pasta(void)
{
    carregar_pasta();
    desenhar_pasta();
    desenhar_cabecalho(0);
    desenhar_lista();
    desenhar_rodape();
    detalhes();
}

static void entrar_na_pasta(const Item *it)
{
    if ((u32)str_tam(caminho) + str_tam(it->nome) + 2 >= sizeof(caminho)) return;
    caminho_juntar(caminho, it->nome, sizeof(caminho));
    abrir_tela_pasta();
}

static void voltar_pasta(void)
{
    u16 n = str_tam(caminho);
    if (n <= 1 || na_raiz()) return;
    while (n > 1 && caminho[n - 1] != '/') n--;
    if (n > 1) n--;
    caminho[n] = 0;
    abrir_tela_pasta();
}

/* -- jogar */
static void progresso(u32 feito, u32 total)
{
    if ((feito & 0xFFFF) && feito != total) return;     /* a cada 64 KB */
    tela_progresso(feito, total);
    dicas_de_pasta = 0xFF;
}

static const char *msg_jogo(u8 r)
{
    static const char *const m[] = {"", "Não deu para abrir o arquivo",
                                    "Não deu para ler o cartão",
                                    "Jogo grande demais para o console",
                                    "O jogo foi lido com erro. Tente de novo"};
    return r < 5 ? m[r] : "Erro";
}

static u8 abrir_jogo(const char *cam, u8 com_save)
{
    u8 r, gancho = 0;
    depuracao_etapa = "JOGO: CARREGAR";
    r = jogo_carregar(cam, progresso);
    if (r) return r;
    if (jogo.tam_jogo > RESIDENTE_INI) {
        /* jogo de mais de 4,8 MB (mapeador): nada pode morar dentro dele */
        jogo_marcar(cam);
        return JOGO_OK;
    }
    {
        char pat[200];
        caminho_do_jogo(pat, sizeof(pat), cam, "/TECTOY/PATCH/", ".PAT");
        gancho = patches_aplicar(pat, com_save) > 0;
    }
    if (com_save) {
        u32 ini, tam;
        /* jogo grande comeca com a ROM no lugar: a SRAM fica guardada */
        save_desvio_sram = patches_banco_fim ? BANCO_DESVIO : 0;
        save_restaurar();
        if (patches_banco_fim) {
            vigia_banco(patches_banco_fim);
        } else if (!gancho && save_info(jogo.cabecalho, &ini, &tam) && tam >= 16) {
            vigia_somar_sram(ini, ini + tam);       /* sem patch: grava com word */
            gancho = 1;
        }
    }
    cheats_carregar(cam);
    if (cheats_aplicar()) gancho = 1;
    if (gancho) vigia_ligar();
    jogo_marcar(cam);
    return JOGO_OK;
}

static void jogar(const Item *it)
{
    char cam[200];
    u8 r;
    u32 op;
    caminho_do_item(cam, sizeof(cam), it);
    if (cab_de != cursor) detalhes();
    op = opcoes_do_jogo(cab_atual);
    opcoes_aplicar(op, cab_atual);
    r = abrir_jogo(cam, !(op & OP_SEM_SAVE));
    if (r) {
        const char *erro = msg_jogo(r);
        tela_cabecalho(nome_tela, &erro, 1, 0);        /* erro em vermelho no subtitulo */
        esperar_quadros(150);
        dicas_de_pasta = 0xFF;
        desenhar_rodape();
        detalhes();
        return;
    }
    jogo_iniciar();
}

/* -- Reset durante um jogo. O firmware apaga a RAM no Reset, entao o jogo
 * recomeca como num Reset de cartucho; a SRAM fica na SDRAM. O cartao so e
 * usado se faltou gravar o save ou se a imagem do jogo mudou.
 * Start segurado vai para o menu. */
static u8 religar_residente(void)
{
    return !vigia_no_jogo() || vigia_ligar();
}

static void tela_reset(const char *texto)
{
    static const char *const nada[] = {0};
    u16 n = str_tam(jogo_caminho);
    while (n && jogo_caminho[n - 1] != '/') n--;
    nome_bonito(nome_tela, jogo_caminho + n, sizeof(nome_tela));
    tela_cabecalho(nome_tela, NULL, 0, 0xFF);
    tela_limpar_corpo();
    capa_vazia(nome_tela);
    tela_texto(0, texto, C_PRETO);
    tela_rodape(nada, 0, NULL);
    vdp_tela(1);
}

static void voltar_ao_jogo(void)
{
    u8 r, gravou = 0, pendente, refazer;
    if (pad_ler() & BTN_START) return;
    depuracao_etapa = "RESET: CONFERIR";
    vigia_banco_desfazer();
    vigia_onde_sram();
    pendente = vigia_pendente();
    refazer = jogo_conferir_imagem(NULL) || !religar_residente();
    /* o jogo so volta a rodar direito com o hardware do SD preparado */
    r = sd_iniciar();
    if (!pendente && !refazer && !r) {
        if (pad_ler() & BTN_START) return;
        jogo_iniciar();
    }

    tela_reset(refazer ? "Lendo o jogo de novo..." : "Salvando no cartão...");
    if (!r) r = fat_montar();
    if (!r && pendente) {
        sd_proteger_programa(jogo.end_menu, jogo.end_menu + JOGO_COPIA_MENU);
        save_gravar(&gravou);
        if (gravou) r = sd_voltar();
        if (gravou && !r) r = fat_montar();
    }
    if (!r && refazer)
        r = abrir_jogo(jogo_caminho, !(opcoes_do_jogo(jogo.cabecalho) & OP_SEM_SAVE));
    if (r) {
        tela_texto(2, r == JOGO_ERRO_ABRIR ? msg_jogo(r) : "Não deu para ler o cartão", C_VERMELHO);
        esperar_quadros(180);
        return;
    }
    jogo_iniciar();
}

/* -- menu */
/* rapido: segurando o direcional, o titulo grande espera a lista parar */
static void mover(u8 novo, u8 rapido)
{
    u16 ant = cursor, topo_ant = topo, ultimo = n_itens ? n_itens - 1 : 0;
    if ((novo & BTN_CIMA) && cursor > 0) cursor--;
    if ((novo & BTN_BAIXO) && cursor < ultimo) cursor++;
    if (novo & BTN_ESQ) cursor = cursor >= TELA_LINHAS_LISTA ? cursor - TELA_LINHAS_LISTA : 0;
    if (novo & BTN_DIR) cursor = cursor + TELA_LINHAS_LISTA < ultimo ? cursor + TELA_LINHAS_LISTA : ultimo;
    /* paginas de 9: a pagina so e redesenhada quando o cursor sai dela */
    topo = (u16)(cursor - cursor % TELA_LINHAS_LISTA);
    if (cursor == ant) return;
    if (topo != topo_ant) desenhar_lista();
    else {
        desenhar_linha(ant);
        desenhar_linha(cursor);
    }
    if (!rapido) desenhar_cabecalho(0);
    desenhar_rodape();
}

static u8 montar_cartao(void)
{
    return !sd_iniciar() && !fat_montar();
}

#define REPETE_ESPERA 18      /* quadros ate comecar a repetir */
#define REPETE_PASSO  2

int main(void)
{
    u8 ant = 0xFF, parado = 0, segurando = 0, titulo_pendente = 0, rolagem_pendente = 1;

    depuracao_etapa = "VIDEO";
    rk_sys_mode(0x0017);
    /* o menu roda a ~9 MHz (o valor do Neto para jogos); o jogo volta ao
     * clock fiel em jogo_iniciar */
    RK_M68K_CLK = 0x0003;
    vdp_init();
    texto_init();
    pad_init();
    psg_silenciar();
    z80_seguro();
    texto_iniciar();
    tela_iniciar();

    jogo_preparar();
    if (jogo_retorno()) {
        voltar_ao_jogo();
        jogo_esquecer();
    }
    if (!montar_cartao()) {
        static const char *const nada[] = {0};
        tela_cabecalho("Sem cartão", NULL, 0, 0xFF);
        tela_limpar_corpo();
        tela_texto(0, "Encaixe o cartão e ligue de novo", C_PRETO);
        tela_rodape(nada, 0, NULL);
        vdp_tela(1);
        for (;;) vdp_esperar_vblank();
    }
    abrir_tela_pasta();
    if (!n_itens) {
        str_copiar(caminho, "/", sizeof(caminho));
        str_copiar(raiz, "/", sizeof(raiz));
        abrir_tela_pasta();
    }
    vdp_tela(1);

    depuracao_etapa = "MENU";
    for (;;) {
        u8 p, novo;
        vdp_esperar_vblank();
        u8 repetindo = 0;
        p = pad_ler();
        novo = p & ~ant;
        ant = p;
        /* segurando o direcional: repete depois de um tempo */
        if (p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR) && !novo) {
            if (++segurando >= REPETE_ESPERA) {
                segurando = REPETE_ESPERA - REPETE_PASSO;
                novo = p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR);
                repetindo = 1;
            }
        } else if (!(p & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR))) {
            segurando = 0;
        }
        if (!novo && titulo_pendente && !segurando) {
            desenhar_cabecalho(0);
            titulo_pendente = 0;
        }
        if (novo) rolagem_pendente = 1;
        if (!novo) {
            if (parado < ESPERA_CAPA && ++parado == ESPERA_CAPA) detalhes();
            else if (rolagem_pendente) {
                rolagem_do_cursor();
                rolagem_pendente = 0;
            } else {
                rolar();
            }
            continue;
        }
        if (novo & (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR)) {
            u16 c = cursor;
            mover(novo, repetindo);
            if (cursor != c) parado = 0;
            if (repetindo) titulo_pendente = 1;
            continue;
        }
        if (novo & BTN_B) {
            voltar_pasta();
            parado = ESPERA_CAPA;
            continue;
        }
        if (!n_itens) continue;
        if (itens[cursor].pasta) {
            if (novo & (BTN_A | BTN_START)) {
                entrar_na_pasta(&itens[cursor]);
                parado = ESPERA_CAPA;
            }
            continue;
        }
        if (novo & BTN_C) {
            char cam[200];
            u8 jogar_agora;
            if (cab_de != cursor) detalhes();
            caminho_do_item(cam, sizeof(cam), &itens[cursor]);
            cheats_carregar(cam);
            jogar_agora = opcoes_tela(nome_tela, cab_atual);
            if (jogar_agora) jogar(&itens[cursor]);
            desenhar_cabecalho(1);
            desenhar_lista();
            desenhar_pasta();
            dicas_de_pasta = 0xFF;
            desenhar_rodape();
            continue;
        }
        if (novo & (BTN_A | BTN_START)) jogar(&itens[cursor]);
    }
}
