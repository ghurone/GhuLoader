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

#define MAX_ITENS 250           /* ordenar() usa indice de 8 bits */
#define ESPERA_CAPA 8           /* quadros parado antes de ler capa e cabecalho */

/* Os nomes ficam um atras do outro (a media e 35 bytes): o espaco de 250
 * nomes de 64 bytes guarda nomes de ate FAT_NOME_MAX. nome_de diz onde cada
 * um comeca. */
#define NOMES_BYTES (16250 - 2 * MAX_ITENS)
static char nomes[NOMES_BYTES] RAM_ALTA;
static u16 nome_de[MAX_ITENS] RAM_ALTA;
static u16 nomes_usados;
/* onde a ROM e a capa de cada item comecam no cartao, achado ao abrir a
 * pasta: parar num jogo le cabecalho e capa sem procurar nas pastas. Os
 * bits altos de cluster_item (o FAT32 usa 28) dizem pasta e .SMD. */
#define ITEM_SMD     0x80000000UL
#define ITEM_PASTA   0x40000000UL
#define ITEM_CLUSTER 0x0FFFFFFFUL
static u32 cluster_item[MAX_ITENS], cluster_capa[MAX_ITENS];
static u16 tam_capa[MAX_ITENS];
static u16  n_itens, cursor, topo;
static char caminho[160] = "/TECTOY/ROM";
static char raiz[160] = "/TECTOY/ROM";       /* B nao sobe alem daqui */
static Rolagem rolagem;
static char nome_tela[FAT_NOME_MAX];

/* -- nomes */
static const char *nome_item(u16 k)
{
    return nomes + nome_de[k];
}

static u8 eh_pasta(u16 k)
{
    return (cluster_item[k] & ITEM_PASTA) != 0;
}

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

static void caminho_do_item(char *d, u16 max, u16 k)
{
    str_copiar(d, caminho, max);
    caminho_juntar(d, nome_item(k), max);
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

/* -- controle: apertos que chegam enquanto o menu desenha ou le o cartao */
#define DIRECOES (BTN_CIMA | BTN_BAIXO | BTN_ESQ | BTN_DIR)
static u8 ant = 0xFF, pendentes;

static void espiar(void)
{
    u8 p = pad_ler();
    pendentes |= p & ~ant;
    ant = p;
}

/* -- desenho */
static void desenhar_cabecalho(u8 com_info)
{
    const char *partes[3];
    u8 n = 0;
    if (!n_itens) {
        tela_cabecalho(na_raiz() ? "Jogos" : nome_pasta(), NULL, 0, 0xFF);
        return;
    }
    nome_bonito(nome_tela, nome_item(cursor), sizeof(nome_tela));
    if (eh_pasta(cursor) && na_raiz()) {
        /* comeco: o titulo e a biblioteca, nao a pasta escolhida */
        static char pastas[16], jogos[16];
        u16 k, n_pastas = 0;
        str_copiar(nome_tela, nome_item(cursor), sizeof(nome_tela));
        for (k = 0; k < n_itens; k++) n_pastas += eh_pasta(k);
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
    if (eh_pasta(cursor)) {
        str_copiar(nome_tela, nome_item(cursor), sizeof(nome_tela));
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
    u8 pasta_aqui = n_itens && eh_pasta(cursor), tipo = (u8)(pasta_aqui | na_raiz() << 1);
    /* "13/15": a pasta fica acima da lista (tela_pasta) */
    dir[0] = 0;
    if (n_itens) {
        str_juntar_num(dir, cursor + 1, sizeof(dir));
        str_juntar(dir, "/", sizeof(dir));
        str_juntar_num(dir, n_itens, sizeof(dir));
    }
    if (tipo != dicas_de_pasta) {
        if (na_raiz()) tela_dicas(pasta_aqui ? pasta_raiz : jogo_raiz, pasta_aqui ? 1 : 2);
        else tela_dicas(pasta_aqui ? pasta : jogo, pasta_aqui ? 2 : 3);
        dicas_de_pasta = tipo;
    }
    tela_posicao(dir);
}

/* nome do item como aparece na lista */
static void nome_na_lista(char *d, u16 k)
{
    if (eh_pasta(k)) str_copiar(d, nome_item(k), FAT_NOME_MAX);
    else nome_bonito(d, nome_item(k), FAT_NOME_MAX);
}

/* Linhas da lista por desenhar (bit i = linha i). Cada linha leva perto de
 * um quadro: a do cursor vai primeiro, e as outras esperam se o controle ja
 * pediu outro movimento. */
static u16 sujas;

static void desenhar_uma(u8 i)
{
    u16 k = topo + i;
    char nome[FAT_NOME_MAX];
    if (!(sujas & (1u << i))) return;
    sujas &= (u16)~(1u << i);
    if (k >= n_itens) {
        tela_linha(i, i == 0 && !n_itens ? "Nenhum jogo nesta pasta" : NULL, 0, 0);
        return;
    }
    nome_na_lista(nome, k);
    tela_linha(i, nome, k == cursor, eh_pasta(k));
    espiar();
}

static void desenhar_sujas(void)
{
    u8 i;
    desenhar_uma((u8)(cursor - topo));
    for (i = 0; i < TELA_LINHAS_LISTA && sujas && !(pendentes & DIRECOES); i++)
        desenhar_uma(i);
}

static void desenhar_lista(void)
{
    sujas = (1u << TELA_LINHAS_LISTA) - 1;
    tela_trilho(topo, n_itens);
    desenhar_sujas();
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
    rolagem_zerar(&rolagem, tela_sobra(nome, NULL, eh_pasta(cursor)));
}

static void rolar(void)
{
    char nome[FAT_NOME_MAX];
    s16 r = rolagem_quadro(&rolagem);
    if (r < 0) return;
    nome_na_lista(nome, cursor);
    tela_linha_rolada((u8)(cursor - topo), nome, NULL, eh_pasta(cursor), 0, r);
}

static void ler_cabecalho(void)
{
    FatArq a;
    u8 smd = (cluster_item[cursor] & ITEM_SMD) != 0;
    fat_arq_de(&a, cluster_item[cursor] & ITEM_CLUSTER, JOGO_CAB_BYTES(smd));
    memset(cab_atual, 0, sizeof(cab_atual));
    if (!jogo_ler_cabecalho_de(&a, smd, (u8 *)jogo_bloco) &&
        !memcmp((const u8 *)jogo_bloco + 0x100, "SEGA", 4))
        memcpy(cab_atual, jogo_bloco, sizeof(cab_atual));
    info_ler(cab_atual, nome_item(cursor));
    cab_de = cursor;
}

static void mostrar_capa(void)
{
    FatArq a;
    if (!cluster_capa[cursor]) {
        capa_vazia(nome_tela);
        return;
    }
    fat_arq_de(&a, cluster_capa[cursor], tam_capa[cursor]);
    if (capa_carregar_de(&a)) capa_vazia(nome_tela);
}

/* capa e cabecalho do item atual: le do cartao depois de parar no item */
static void detalhes(void)
{
    if (!n_itens) {
        desenhar_cabecalho(0);
        capa_vazia(nome_pasta());
        return;
    }
    if (!eh_pasta(cursor)) ler_cabecalho();
    desenhar_cabecalho(1);
    espiar();
    if (eh_pasta(cursor)) capa_vazia(nome_tela);
    else mostrar_capa();
    espiar();
}

/* -- pastas */
static u8 vem_antes(u8 a, u8 b)
{
    if (eh_pasta(a) != eh_pasta(b)) return eh_pasta(a);
    return str_comparar_sem_caixa(nome_item(a), nome_item(b)) < 0;
}

/* ordena indices e depois poe cada item no lugar uma vez; os nomes nao
 * saem do lugar, so nome_de e cluster_item */
static void ordenar(void)
{
    static const u8 passos[] = {132, 57, 23, 10, 4, 1};
    static u8 ordem[MAX_ITENS], feito[MAX_ITENS];
    u16 i, j, p;
    for (i = 0; i < n_itens; i++) ordem[i] = (u8)i;
    for (p = 0; p < sizeof(passos); p++) {
        u16 h = passos[p];
        for (i = h; i < n_itens; i++) {
            u8 v = ordem[i];
            for (j = i; j >= h && vem_antes(v, ordem[j - h]); j -= h)
                ordem[j] = ordem[j - h];
            ordem[j] = v;
        }
    }
    memset(feito, 0, n_itens);
    for (i = 0; i < n_itens; i++) {
        u16 tn;
        u32 tc;
        if (feito[i] || ordem[i] == i) continue;
        tn = nome_de[i];
        tc = cluster_item[i];
        for (j = i;;) {
            u16 k = ordem[j];
            feito[j] = 1;
            if (k == i) {
                nome_de[j] = tn;
                cluster_item[j] = tc;
                break;
            }
            nome_de[j] = nome_de[k];
            cluster_item[j] = cluster_item[k];
            j = k;
        }
    }
}

/* nome sem a extensao e sem caixa, numa conta de 32 bits: liga a ROM a capa.
 * Uma passada so: guarda a conta de antes de cada ponto. */
static u32 marca_do_nome(const char *s)
{
    u32 h = 5381, ate_ponto = 0;
    u8 c, ponto = 0;
    while ((c = (u8)*s++) != 0) {
        if (c == '.') {
            ate_ponto = h;
            ponto = 1;
        }
        if (c >= 'a' && c <= 'z') c = (u8)(c - 32);
        h = (h << 5) + h + c;
    }
    return ponto ? ate_ponto : h;
}

/* Uma passada na pasta das capas guarda onde cada uma comeca. As marcas
 * ficam no bloco de 8 KB, livre aqui, com uma lista por byte baixo. */
static void achar_capas(void)
{
    u32 *marca = (u32 *)jogo_bloco;
    u8 *primeiro = (u8 *)(marca + MAX_ITENS), *seguinte = primeiro + 256;
    char pasta[160];
    FatDir d;
    FatEntrada e;
    u16 k;
    memset(cluster_capa, 0, sizeof(cluster_capa));
    memset(primeiro, 0xFF, 256);
    for (k = 0; k < n_itens; k++) {
        if (eh_pasta(k)) continue;
        marca[k] = marca_do_nome(nome_item(k));
        seguinte[k] = primeiro[(u8)marca[k]];
        primeiro[(u8)marca[k]] = (u8)k;
    }
    capa_pasta(pasta, sizeof(pasta), caminho);
    if (fat_dir_abrir(&d, pasta)) return;
    while (fat_dir_ler(&d, &e)) {
        u32 h;
        if ((e.atr & FAT_ATR_PASTA) || !str_termina_com(e.nome, ".CAP")) continue;
        h = marca_do_nome(e.nome);
        for (k = primeiro[(u8)h]; k != 0xFF; k = seguinte[k])
            if (marca[k] == h) {
                cluster_capa[k] = e.cluster;
                tam_capa[k] = (u16)min_u32(e.tam, 0xFFFF);
                break;
            }
    }
}

static u8 eh_rom(const char *nome)
{
    const char *ext = nome + str_tam(nome);
    while (ext > nome && *ext != '.') ext--;
    return str_igual_sem_caixa(ext, ".BIN") || str_igual_sem_caixa(ext, ".MD") ||
           str_igual_sem_caixa(ext, ".GEN") || str_igual_sem_caixa(ext, ".SMD");
}

static void carregar_pasta(void)
{
    FatDir d;
    FatEntrada e;
    n_itens = cursor = topo = nomes_usados = 0;
    if (!fat_dir_abrir(&d, caminho))
        while (n_itens < MAX_ITENS && fat_dir_ler(&d, &e)) {
            u8 pasta = (e.atr & FAT_ATR_PASTA) ? 1 : 0;
            u16 tam = str_tam(e.nome) + 1;
            if (e.atr & 0x06) continue;                 /* oculto ou sistema */
            if (!pasta && !eh_rom(e.nome)) continue;
            if (nomes_usados + tam > NOMES_BYTES) break;
            memcpy(nomes + nomes_usados, e.nome, tam);
            nome_de[n_itens] = nomes_usados;
            nomes_usados += tam;
            cluster_item[n_itens] = e.cluster | (pasta ? ITEM_PASTA : 0) |
                                    (!pasta && jogo_eh_smd(e.nome, e.tam) ? ITEM_SMD : 0);
            n_itens++;
        }
    ordenar();
    achar_capas();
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
    desenhar_lista();
    desenhar_rodape();
    detalhes();
}

static void entrar_na_pasta(u16 k)
{
    if ((u32)str_tam(caminho) + str_tam(nome_item(k)) + 2 >= sizeof(caminho)) return;
    caminho_juntar(caminho, nome_item(k), sizeof(caminho));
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

static void jogar(u16 k)
{
    char cam[200];
    u8 r;
    u32 op;
    caminho_do_item(cam, sizeof(cam), k);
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
/* o titulo grande e a capa so mudam quando o cursor para (detalhes) */
static void mover(u8 novo)
{
    u16 antes = cursor, topo_ant = topo, ultimo = n_itens ? n_itens - 1 : 0;
    if ((novo & BTN_CIMA) && cursor > 0) cursor--;
    if ((novo & BTN_BAIXO) && cursor < ultimo) cursor++;
    if (novo & BTN_ESQ) cursor = cursor >= TELA_LINHAS_LISTA ? cursor - TELA_LINHAS_LISTA : 0;
    if (novo & BTN_DIR) cursor = cursor + TELA_LINHAS_LISTA < ultimo ? cursor + TELA_LINHAS_LISTA : ultimo;
    /* paginas de 9: a pagina so e redesenhada quando o cursor sai dela */
    topo = (u16)(cursor - cursor % TELA_LINHAS_LISTA);
    if (cursor == antes) return;
    if (topo != topo_ant) {
        sujas = (1u << TELA_LINHAS_LISTA) - 1;
        tela_trilho(topo, n_itens);
    } else {
        sujas |= (u16)(1u << (antes - topo));
    }
    sujas |= (u16)(1u << (cursor - topo));
    desenhar_uma((u8)(cursor - topo));
    desenhar_rodape();
    desenhar_sujas();
}

static u8 montar_cartao(void)
{
    return !sd_iniciar() && !fat_montar();
}

#define REPETE_ESPERA 18      /* quadros ate comecar a repetir */
#define REPETE_PASSO  2

int main(void)
{
    u8 parado = 0, segurando = 0, rolagem_pendente = 1;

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
        p = pad_ler();
        novo = (u8)((p & ~ant) | pendentes);
        pendentes = 0;
        ant = p;
        /* segurando o direcional: repete depois de um tempo */
        if (p & DIRECOES && !novo) {
            if (++segurando >= REPETE_ESPERA) {
                segurando = REPETE_ESPERA - REPETE_PASSO;
                novo = p & DIRECOES;
            }
        } else if (!(p & DIRECOES)) {
            segurando = 0;
        }
        if (novo) rolagem_pendente = 1;
        if (!novo) {
            if (sujas) desenhar_sujas();
            else if (parado < ESPERA_CAPA && ++parado == ESPERA_CAPA) detalhes();
            else if (rolagem_pendente) {
                rolagem_do_cursor();
                rolagem_pendente = 0;
            } else {
                rolar();
            }
            continue;
        }
        if (novo & DIRECOES) {
            u16 c = cursor;
            mover(novo);
            if (cursor != c) parado = 0;
            continue;
        }
        if (novo & BTN_B) {
            voltar_pasta();
            parado = ESPERA_CAPA;
            continue;
        }
        if (!n_itens) continue;
        if (eh_pasta(cursor)) {
            if (novo & (BTN_A | BTN_START)) {
                entrar_na_pasta(cursor);
                parado = ESPERA_CAPA;
            }
            continue;
        }
        if (novo & BTN_C) {
            char cam[200];
            u8 jogar_agora;
            if (cab_de != cursor) detalhes();
            caminho_do_item(cam, sizeof(cam), cursor);
            cheats_carregar(cam);
            jogar_agora = opcoes_tela(nome_tela, cab_atual);
            if (jogar_agora) jogar(cursor);
            desenhar_cabecalho(1);
            desenhar_lista();
            desenhar_pasta();
            dicas_de_pasta = 0xFF;
            desenhar_rodape();
            continue;
        }
        if (novo & (BTN_A | BTN_START)) jogar(cursor);
    }
}
