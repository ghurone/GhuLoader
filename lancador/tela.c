/* tela.c - desenho do lancador (tema Caixa) */
#include "tela.h"
#include "texto.h"
#include "md.h"
#include "jogo.h"
#include "bandeiras.h"

/* blocos na VRAM (0-111 e a fonte 8x8 do md.c) */
#define V_GRADE     112   /* 3 blocos */
#define V_CABECALHO 116   /* 36x5 */
#define V_RODAPE    296   /* 36x2 */
#define V_LISTA     368   /* 9 x 21x2 */
#define V_TRILHO    746   /* 1x18 */
#define V_MOLDURA   764   /* 1x20 + 1x20 + 13x1 + 13x1 */
#define V_PASTA     1064  /* 21x1, depois da capa (830-1063) */

static u32 buf_linha[36 * 2 * 8];          /* faixas de ate 36x2 blocos */

static Faixa faixa(u8 larg, u8 alt, u16 vram, u32 *px)
{
    Faixa f;
    f.px = px;
    f.larg = larg;
    f.alt = alt;
    f.vram = vram;
    return f;
}

static void paletas(void)
{
    vdp_cor(C_FUNDO, COR(6, 6, 6));
    vdp_cor(C_GRADE, COR(5, 5, 5));
    vdp_cor(C_PRETO, COR(0, 0, 0));
    vdp_cor(C_CINZA, COR(2, 2, 2));
    vdp_cor(C_VERMELHO, COR(6, 1, 0));
    vdp_cor(C_BRANCO, COR(7, 7, 7));
    vdp_cor(C_SOMBRA, COR(4, 4, 4));
    vdp_cor(C_AZUL, COR(1, 2, 6));
    vdp_cor(C_VERDE, COR(0, 5, 1));
    vdp_cor(C_AMARELO, COR(7, 6, 0));
    vdp_cor(C_AZUL_ESCURO, COR(0, 1, 4));
}

/* grade de 16 px no plano B: linha em cima nas linhas pares, a esquerda
 * nas colunas pares */
static void grade(void)
{
    static const u32 blocos[3][8] = {
        {0x22222222, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000},
        {0x22222222, 0, 0, 0, 0, 0, 0, 0},
        {0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000, 0x20000000},
    };
    u8 i, col, lin;
    vdp_vram_endereco(V_GRADE * 32);
    for (i = 0; i < 3 * 8; i++) {
        u32 v = blocos[i / 8][i % 8];
        VDP_DATA16 = (u16)(v >> 16);
        VDP_DATA16 = (u16)v;
    }
    vdp_vram_endereco(PLANO_B);
    for (lin = 0; lin < 32; lin++)
        for (col = 0; col < PLANO_LARG; col++) {
            u8 cima = !(lin & 1), esq = !(col & 1);
            VDP_DATA16 = cima && esq ? V_GRADE : cima ? V_GRADE + 1 : esq ? V_GRADE + 2 : 0;
        }
}

/* moldura de 1 px e sombra de 2 px em volta da imagem (x 16-119, a partir
 * de y 48), da altura dela: capa 18 blocos, tela do jogo 9. Plano A com
 * fundo transparente: a grade aparece por tras. */
void tela_moldura(u8 alt_blocos)
{
    Faixa f;
    s16 y, h = (s16)(alt_blocos * 8);
    u8 x;
    f = faixa(1, 20, V_MOLDURA, buf_linha);            /* x 8-15, y 40-199 */
    faixa_limpar(&f, C_TRANSP);
    faixa_ret(&f, 7, 7, 1, (s16)(h + 2), C_PRETO);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 1, 5, 0);
    f = faixa(1, 20, V_MOLDURA + 20, buf_linha);       /* x 120-127 */
    faixa_limpar(&f, C_TRANSP);
    faixa_ret(&f, 0, 7, 1, (s16)(h + 2), C_PRETO);
    for (y = 11; y < h + 11; y++) faixa_ret(&f, 1, y, 2, 1, C_SOMBRA);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 15, 5, 0);
    f = faixa(13, 1, V_MOLDURA + 40, buf_linha);       /* y 40-47, x 16-119 */
    faixa_limpar(&f, C_TRANSP);
    faixa_ret(&f, 0, 7, 104, 1, C_PRETO);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 2, 5, 0);
    f = faixa(13, 1, V_MOLDURA + 53, buf_linha);       /* embaixo da imagem */
    faixa_limpar(&f, C_TRANSP);
    faixa_ret(&f, 0, 0, 104, 1, C_PRETO);
    faixa_ret(&f, 3, 1, 101, 2, C_SOMBRA);
    faixa_enviar(&f);
    if (alt_blocos < 18) {                             /* tira a base da capa */
        vdp_vram_endereco((u16)(PLANO_A + (24 * PLANO_LARG + 2) * 2));
        for (x = 0; x < 13; x++) VDP_DATA16 = 0;
    }
    faixa_mapa(&f, PLANO_A, 2, (u8)(6 + alt_blocos), 0);
}

void tela_iniciar(void)
{
    vdp_reg(7, 0x01);                                  /* fundo = paleta 0, cor 1 */
    paletas();
    grade();
    tela_moldura(18);
}

void tela_cabecalho(const char *titulo, const char *const *partes, u8 n_partes, u8 destaque)
{
    /* 36x5 blocos = 5,6 KB: usa o bloco de 8 KB do jogo, livre no menu */
    Faixa f = faixa(36, 5, V_CABECALHO, (u32 *)jogo_bloco);
    s16 x = 0;
    u8 i;
    faixa_limpar(&f, C_TRANSP);
    faixa_texto(&f, 0, 2, titulo, &fonte_titulo, C_PRETO, 288);
    for (i = 0; i < n_partes; i++)
        x = faixa_texto(&f, x, 28, partes[i], &fonte_texto,
                        i == destaque ? C_VERMELHO : C_CINZA, 0) + 10;
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 2, 0, 0);
}

/* disquete 8x8: o jogo salva o progresso */
static void icone_save(Faixa *f, s16 x, s16 y, u8 cor)
{
    static const char *const d = "#######." "#.....##" "#.....##" "########"
                                 "########" "##....##" "##.##.##" "########";
    s16 i, j;
    for (j = 0; j < 8; j++)
        for (i = 0; i < 8; i++)
            if (d[j * 8 + i] == '#') faixa_ponto(f, (s16)(x + i), (s16)(y + j), cor);
}

void tela_cabecalho_jogo(const char *titulo, const u8 *bandeiras, u8 n_bandeiras,
                         const char *ano, u8 salva)
{
    Faixa f = faixa(36, 5, V_CABECALHO, (u32 *)jogo_bloco);
    s16 x = 0;
    u8 i;
    faixa_limpar(&f, C_TRANSP);
    faixa_texto(&f, 0, 2, titulo, &fonte_titulo, C_PRETO, 288);
    for (i = 0; i < n_bandeiras; i++) {
        bandeira_desenhar(&f, x, 31, bandeiras[i]);
        x += BANDEIRA_LARG + 4;
    }
    if (ano && ano[0]) x = (s16)(faixa_texto(&f, (s16)(x + (n_bandeiras ? 3 : 0)), 28, ano,
                                             &fonte_texto, C_CINZA, 0) + 9);
    if (salva) icone_save(&f, x, 32, C_VERMELHO);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 2, 0, 0);
}

/* icone de pasta 9x7 */
static void icone_pasta(Faixa *f, s16 x, s16 y, u8 cor)
{
    faixa_ret(f, x, y, 4, 1, cor);
    faixa_ret(f, x, y + 1, 9, 6, cor);
}

/* -- linhas da lista: nome a esquerda; valor opcional a direita, entre
 * setas na linha escolhida. Nome comprido rola (tela_linha_rolada). */
#define LISTA_FIM  162
#define SETA       3                    /* triangulo 3x5 */

static s16 largura_valor(const char *valor, u8 sel)
{
    if (!valor) return 0;
    return (s16)(texto_largura(valor, &fonte_texto) + (sel ? 2 * (SETA + 4) : 0));
}

static s16 x_nome(u8 pasta)
{
    return pasta ? 21 : 8;
}

/* onde o nome tem que acabar */
static s16 fim_nome(const char *valor, u8 setas)
{
    return valor ? (s16)(LISTA_FIM - largura_valor(valor, setas) - 10) : 160;
}

static void seta(Faixa *f, s16 x, u8 para_direita, u8 cor)
{
    s16 k;
    for (k = 0; k < SETA; k++) {
        s16 h = (s16)(1 + 2 * k);
        faixa_ret(f, para_direita ? x + SETA - 1 - k : x + k, 7 - k, 1, h, cor);
    }
}

/* valor em vermelho: diferente do padrao (ligado, escolhido a mao) */
static void desenhar_valor(Faixa *f, const char *valor, u8 sel, u8 setas, u8 destaque)
{
    s16 x = (s16)(LISTA_FIM - largura_valor(valor, setas));
    u8 cor = destaque ? C_VERMELHO : sel ? C_BRANCO : C_CINZA;
    if (!setas) {
        faixa_texto(f, x, 1, valor, &fonte_texto, cor, 0);
        return;
    }
    seta(f, x, 0, C_BRANCO);
    faixa_texto(f, (s16)(x + SETA + 4), 1, valor, &fonte_texto, cor, 0);
    seta(f, (s16)(LISTA_FIM - SETA), 1, C_BRANCO);
}

/* setas so onde o lado muda o valor */
static void linha_lista(u8 i, const char *nome, const char *valor, u8 sel, u8 pasta,
                        u8 destaque, u8 setas, s16 rolagem)
{
    Faixa f = faixa(21, 2, (u16)(V_LISTA + i * 42), buf_linha);
    u8 fundo = sel ? C_PRETO : C_TRANSP, cor = sel ? C_BRANCO : C_PRETO;
    s16 x = x_nome(pasta), fim;
    setas = setas && sel;
    fim = fim_nome(valor, setas);
    faixa_limpar(&f, fundo);
    if (nome) {
        if (rolagem) {
            /* desenha deslocado e limpa o que saiu das margens */
            faixa_texto(&f, (s16)(x - rolagem), 1, nome, &fonte_texto, cor, 0);
            faixa_ret(&f, 0, 0, x, 16, fundo);
            faixa_ret(&f, fim, 0, (s16)(168 - fim), 16, fundo);
        } else {
            faixa_texto(&f, x, 1, nome, &fonte_texto, cor, (s16)(fim - x));
        }
        if (pasta) icone_pasta(&f, 8, 5, sel ? C_BRANCO : C_CINZA);
        if (valor) desenhar_valor(&f, valor, sel, setas, destaque);
    }
    if (sel) faixa_ret(&f, 0, 0, 3, 16, C_VERMELHO);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 17, (u8)(6 + i * 2), 0);
}

void tela_linha(u8 i, const char *texto, u8 selecionada, u8 pasta)
{
    linha_lista(i, texto, NULL, selecionada, pasta, 0, 0, 0);
}

void tela_opcao(u8 i, const char *rotulo, const char *valor, u8 selecionada, u8 destaque)
{
    linha_lista(i, rotulo, valor, selecionada, 0, destaque, 1, 0);
}

void tela_item(u8 i, const char *rotulo, const char *valor, u8 selecionada, u8 destaque)
{
    linha_lista(i, rotulo, valor, selecionada, 0, destaque, 0, 0);
}

void tela_linha_rolada(u8 i, const char *nome, const char *valor, u8 pasta, u8 destaque,
                       s16 rolagem)
{
    linha_lista(i, nome, valor, 1, pasta, destaque, 0, rolagem);
}

s16 tela_sobra(const char *nome, const char *valor, u8 pasta)
{
    return (s16)(texto_largura(nome, &fonte_texto) - (fim_nome(valor, 0) - x_nome(pasta)));
}

/* parado 1 s, anda 1 px a cada 2 quadros, parado 1,5 s no fim e volta */
void rolagem_zerar(Rolagem *r, s16 sobra)
{
    r->sobra = sobra;
    r->t = 0;
}

s16 rolagem_quadro(Rolagem *r)
{
    u16 anda;
    if (r->sobra <= 0) return -1;
    anda = (u16)(r->sobra * 2);
    r->t++;
    if (r->t <= 60) return -1;
    if (r->t <= 60 + anda) return (r->t & 1) ? -1 : (s16)((r->t - 60) / 2);
    if (r->t < 60 + anda + 90) return -1;
    r->t = 0;
    return 0;
}

void tela_trilho(u16 topo, u16 total)
{
    Faixa f = faixa(1, 18, V_TRILHO, buf_linha);       /* x 304-311 */
    faixa_limpar(&f, C_TRANSP);
    if (total > TELA_LINHAS_LISTA) {
        u16 alt = (u16)(144UL * TELA_LINHAS_LISTA / total);
        u16 y = (u16)((144UL - alt) * topo / (total - TELA_LINHAS_LISTA));
        if (alt < 8) alt = 8;
        faixa_ret(&f, 5, 0, 1, 144, C_CINZA);
        faixa_ret(&f, 4, (s16)y, 3, (s16)alt, C_PRETO);
    }
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 38, 6, 0);
}

/* botao redondo de 11 px com a letra fina centralizada */
static s16 botao(Faixa *f, s16 x, s16 y, const char *letra)
{
    s16 i, j;
    for (j = 0; j < 11; j++)
        for (i = 0; i < 11; i++)
            if ((i - 5) * (i - 5) + (j - 5) * (j - 5) <= 30) faixa_ponto(f, x + i, y + j, C_PRETO);
    faixa_texto(f, (s16)(x + (11 - texto_largura(letra, &fonte_fina)) / 2), (s16)(y + 2 - 3),
                letra, &fonte_fina, C_FUNDO, 0);
    return (s16)(x + 15);
}

void tela_dicas(const char *const *dicas, u8 n_dicas)
{
    Faixa f = faixa(24, 2, V_RODAPE, buf_linha);       /* x 16-207, y 200-215 */
    s16 x = 0;
    u8 i;
    faixa_limpar(&f, C_TRANSP);
    for (i = 0; i + 1 < n_dicas * 2; i += 2) {
        x = botao(&f, x, 3, dicas[i]);
        x = faixa_texto(&f, x, 2, dicas[i + 1], &fonte_texto, C_PRETO, 0) + 12;
    }
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 2, 25, 0);
}

void tela_posicao(const char *texto)
{
    Faixa f = faixa(12, 2, V_RODAPE + 48, buf_linha);  /* x 208-303 */
    faixa_limpar(&f, C_TRANSP);
    if (texto) {
        s16 w = texto_largura(texto, &fonte_texto);
        faixa_texto(&f, (s16)(w < 96 ? 96 - w : 0), 2, texto, &fonte_texto, C_CINZA, 96);
    }
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 26, 25, 0);
}

/* so 8 px de altura: a letra fica sem acento de maiuscula e com metade da
 * perna do g/p/y, o que basta para nomes de pasta */
static void acima_da_lista(const char *texto, u8 pasta)
{
    Faixa f = faixa(21, 1, V_PASTA, buf_linha);        /* x 136-303 */
    faixa_limpar(&f, C_TRANSP);
    if (texto) {
        s16 x = x_nome(pasta);
        if (pasta) icone_pasta(&f, 8, 0, C_CINZA);
        faixa_texto(&f, x, -3, texto, &fonte_texto, C_CINZA, (s16)(168 - x));
    }
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 17, 5, 0);
}

void tela_pasta(const char *caminho)
{
    acima_da_lista(caminho, 1);
}

void tela_secao(const char *texto)
{
    acima_da_lista(texto, 0);
}

void tela_rodape(const char *const *dicas, u8 n_dicas, const char *direita)
{
    tela_dicas(dicas, n_dicas);
    tela_posicao(direita);
}

void tela_progresso(u32 feito, u32 total)
{
    Faixa f = faixa(36, 2, V_RODAPE, buf_linha);
    s16 x = texto_largura("Carregando", &fonte_texto) + 10, w = 288 - x;
    s16 cheio = total ? (s16)((u32)(w - 4) * (feito >> 8) / (total >> 8 ? total >> 8 : 1)) : 0;
    faixa_limpar(&f, C_TRANSP);
    faixa_texto(&f, 0, 2, "Carregando", &fonte_texto, C_PRETO, 0);
    faixa_ret(&f, x, 4, w, 1, C_PRETO);                /* contorno */
    faixa_ret(&f, x, 12, w, 1, C_PRETO);
    faixa_ret(&f, x, 4, 1, 9, C_PRETO);
    faixa_ret(&f, (s16)(x + w - 1), 4, 1, 9, C_PRETO);
    faixa_ret(&f, (s16)(x + 2), 6, cheio, 5, C_VERMELHO);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 2, 25, 0);
}

void tela_limpar_corpo(void)
{
    u8 i;
    for (i = 0; i < TELA_LINHAS_LISTA; i++) tela_linha(i, NULL, 0, 0);
    tela_trilho(0, 0);
}

void tela_texto(u8 linha, const char *texto, u8 cor)
{
    Faixa f = faixa(21, 2, (u16)(V_LISTA + linha * 42), buf_linha);
    faixa_limpar(&f, C_TRANSP);
    faixa_texto(&f, 8, 1, texto, &fonte_texto, cor, 160);
    faixa_enviar(&f);
    faixa_mapa(&f, PLANO_A, 17, (u8)(6 + linha * 2), 0);
}
