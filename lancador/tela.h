/* tela.h - layout do lancador (tema Caixa) em 320x224.
 *
 *   linhas 0-4   cabecalho: titulo grande e subtitulo     (plano A)
 *   linhas 6-23  capa 13x18 blocos na coluna 2; lista de 9 itens de 16 px
 *                nas colunas 17-37; trilho de posicao na coluna 38
 *   linhas 25-26 rodape com os botoes
 * O plano B e a grade de 16 px; o plano A tem fundo transparente. */
#ifndef TELA_H
#define TELA_H

#include "tipos.h"

#define TELA_LINHAS_LISTA 9

/* cores da paleta 0 */
#define C_TRANSP  0
#define C_FUNDO   1
#define C_GRADE   2
#define C_PRETO   3
#define C_CINZA   4
#define C_VERMELHO 5
#define C_BRANCO  6
#define C_SOMBRA  7
#define C_AZUL    8      /* 8-11: so nas bandeiras */
#define C_VERDE   9
#define C_AMARELO 10
#define C_AZUL_ESCURO 11

void tela_iniciar(void);
/* moldura em volta da imagem da esquerda, da altura dela (em blocos) */
void tela_moldura(u8 alt_blocos);
void tela_cabecalho(const char *titulo, const char *const *partes, u8 n_partes, u8 destaque);
/* jogo: titulo e, embaixo, bandeiras, ano e o disquete de quem salva */
void tela_cabecalho_jogo(const char *titulo, const u8 *bandeiras, u8 n_bandeiras,
                         const char *ano, u8 salva);
void tela_linha(u8 i, const char *texto, u8 selecionada, u8 pasta);
void tela_trilho(u16 topo, u16 total);
/* linha de opcao: nome a esquerda, valor a direita (entre setas na escolhida);
 * destaque = valor em vermelho, diferente do padrao */
void tela_opcao(u8 i, const char *rotulo, const char *valor, u8 selecionada, u8 destaque);
/* como tela_opcao, sem setas: o lado nao muda o valor (A abre ou liga) */
void tela_item(u8 i, const char *rotulo, const char *valor, u8 selecionada, u8 destaque);
/* nome comprido na linha escolhida (sem setas): quanto passa do espaco (<= 0 cabe) e o
 * desenho deslocado. valor pode ser NULL (lista de jogos). */
s16  tela_sobra(const char *nome, const char *valor, u8 pasta);
void tela_linha_rolada(u8 i, const char *nome, const char *valor, u8 pasta, u8 destaque,
                       s16 rolagem);
typedef struct { s16 sobra; u16 t; } Rolagem;
void rolagem_zerar(Rolagem *r, s16 sobra);
s16  rolagem_quadro(Rolagem *r);        /* a cada quadro: deslocamento novo ou -1 */
/* rodape em duas partes: os botoes (x 16-207) mudam pouco; a posicao
 * (x 208-303, alinhada a direita) muda a cada passo da lista */
void tela_dicas(const char *const *dicas, u8 n_dicas);    /* pares "A", "Jogar" */
void tela_posicao(const char *texto);
/* linha fina acima da lista (y 40-47): pasta atual, com icone, ou outro
 * texto (tela_secao). NULL apaga. */
void tela_pasta(const char *caminho);
void tela_secao(const char *texto);
void tela_rodape(const char *const *dicas, u8 n_dicas, const char *direita);
/* barra de carregamento no lugar do rodape */
void tela_progresso(u32 feito, u32 total);
/* corpo livre (telas de mensagem): linha de texto no lugar da lista */
void tela_texto(u8 linha, const char *texto, u8 cor);
void tela_limpar_corpo(void);

#endif
