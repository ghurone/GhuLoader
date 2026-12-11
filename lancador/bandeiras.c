/* bandeiras.c - bandeira de onde o jogo saiu, no cabecalho (13x9 com borda).
 * Vem das marcas do nome do arquivo ("(Brazil)", "(USA, Europe)", "(J)");
 * sem marca, da regiao do cabecalho ($1F0). Japao, EUA e Europa juntos
 * viram o globo. */
#include "bandeiras.h"
#include "tela.h"
#include "util.h"

/* 11x7 por dentro da borda. W branco, R vermelho, B azul, D azul escuro,
 * G verde, Y amarelo, K preto */
static const char *const desenhos[N_BANDEIRAS] = {
    /* Brasil */
    "GGGGGYGGGGG" "GGGYYYYYGGG" "GYYYDDDYYYG" "YYYDDDDDYYY" "GYYYDDDYYYG" "GGGYYYYYGGG" "GGGGGYGGGGG",
    /* EUA */
    "BWBWBRRRRRR" "BBBBBWWWWWW" "BWBWBRRRRRR" "BBBBBWWWWWW" "RRRRRRRRRRR" "WWWWWWWWWWW" "RRRRRRRRRRR",
    /* Europa */
    "BBBBBYBBBBB" "BBBYBBBYBBB" "BBBBBBBBBBB" "BBYBBBBBYBB" "BBBBBBBBBBB" "BBBYBBBYBBB" "BBBBBYBBBBB",
    /* Japao */
    "WWWWWWWWWWW" "WWWWRRRWWWW" "WWWRRRRRWWW" "WWWRRRRRWWW" "WWWRRRRRWWW" "WWWWRRRWWWW" "WWWWWWWWWWW",
    /* Coreia */
    "KWWWWWWWWWK" "WKWWRRRWWKW" "WWWRRRRRWWW" "WWWBBBBBWWW" "WWWWBBBWWWW" "WKWWWWWWWKW" "KWWWWWWWWWK",
    /* China */
    "RYRRRRRRRRR" "YYYRYRRRRRR" "RYRRRRRRRRR" "RRRYRRRRRRR" "RRRRRRRRRRR" "RRRRRRRRRRR" "RRRRRRRRRRR",
    /* mundo */
    "BBBBGGBBBBB" "BBBGGGGBBGB" "BBGGGGBBGGB" "BBBGGBBBGGB" "BBBBGBBBBGB" "BBBBGBBBBBB" "BBBBBBBBBBB",
    /* Espanha */
    "RRRRRRRRRRR" "RRRRRRRRRRR" "YYYYYYYYYYY" "YYYYYYYYYYY" "YYYYYYYYYYY" "RRRRRRRRRRR" "RRRRRRRRRRR",
    /* Franca */
    "DDDDWWWRRRR" "DDDDWWWRRRR" "DDDDWWWRRRR" "DDDDWWWRRRR" "DDDDWWWRRRR" "DDDDWWWRRRR" "DDDDWWWRRRR",
    /* Alemanha */
    "KKKKKKKKKKK" "KKKKKKKKKKK" "RRRRRRRRRRR" "RRRRRRRRRRR" "RRRRRRRRRRR" "YYYYYYYYYYY" "YYYYYYYYYYY",
    /* Italia */
    "GGGGWWWRRRR" "GGGGWWWRRRR" "GGGGWWWRRRR" "GGGGWWWRRRR" "GGGGWWWRRRR" "GGGGWWWRRRR" "GGGGWWWRRRR",
    /* Suecia */
    "BBBYYBBBBBB" "BBBYYBBBBBB" "BBBYYBBBBBB" "YYYYYYYYYYY" "BBBYYBBBBBB" "BBBYYBBBBBB" "BBBYYBBBBBB",
    /* Holanda */
    "RRRRRRRRRRR" "RRRRRRRRRRR" "WWWWWWWWWWW" "WWWWWWWWWWW" "WWWWWWWWWWW" "DDDDDDDDDDD" "DDDDDDDDDDD",
    /* Reino Unido */
    "WDDDWRWDDDW" "DWDDWRWDDWD" "WWWWWRWWWWW" "RRRRRRRRRRR" "WWWWWRWWWWW" "DWDDWRWDDWD" "WDDDWRWDDDW",
};

static u8 cor(char c)
{
    switch (c) {
    case 'W': return C_BRANCO;
    case 'R': return C_VERMELHO;
    case 'B': return C_AZUL;
    case 'D': return C_AZUL_ESCURO;
    case 'G': return C_VERDE;
    case 'Y': return C_AMARELO;
    default:  return C_PRETO;
    }
}

void bandeira_desenhar(Faixa *f, s16 x, s16 y, u8 b)
{
    const char *d = desenhos[b];
    s16 i, j;
    faixa_ret(f, x, y, BANDEIRA_LARG, BANDEIRA_ALT, C_CINZA);
    for (j = 0; j < 7; j++)
        for (i = 0; i < 11; i++) faixa_ponto(f, (s16)(x + 1 + i), (s16)(y + 1 + j), cor(*d++));
}

/* -- de onde e o jogo. So regioes: siglas de idioma do No-Intro (En, Fr,
 * De, Es, Nl...) ficam de fora para "(En,Fr,De)" nao virar bandeira. */
static const struct { const char *nome; u8 b; } marcas[] = {
    {"brazil", B_BRASIL}, {"brasil", B_BRASIL}, {"b", B_BRASIL}, {"br", B_BRASIL},
    {"usa", B_EUA}, {"u", B_EUA}, {"us", B_EUA},
    {"europe", B_EUROPA}, {"e", B_EUROPA}, {"eu", B_EUROPA},
    {"japan", B_JAPAO}, {"j", B_JAPAO}, {"jp", B_JAPAO},
    {"korea", B_COREIA}, {"k", B_COREIA}, {"kr", B_COREIA},
    {"china", B_CHINA}, {"ch", B_CHINA},
    {"world", B_MUNDO}, {"w", B_MUNDO},
    {"spain", B_ESPANHA}, {"s", B_ESPANHA},
    {"france", B_FRANCA}, {"f", B_FRANCA},
    {"germany", B_ALEMANHA}, {"g", B_ALEMANHA},
    {"italy", B_ITALIA}, {"i", B_ITALIA},
    {"sweden", B_SUECIA}, {"sw", B_SUECIA},
    {"netherlands", B_HOLANDA}, {"h", B_HOLANDA},
    {"uk", B_REINO_UNIDO},
    {"jue", 0xFE}, {"ue", 0xFD}, {"ju", 0xFC},       /* siglas juntas do GoodTools */
};

static void juntar(u8 *lista, u8 *n, u8 max, u8 b)
{
    u8 i;
    for (i = 0; i < *n; i++)
        if (lista[i] == b) return;
    if (*n < max) lista[(*n)++] = b;
}

static void marca(const char *p, u8 tam, u8 *lista, u8 *n, u8 max)
{
    char t[16];
    u8 i;
    if (!tam || tam >= sizeof(t)) return;
    memcpy(t, p, tam);
    t[tam] = 0;
    for (i = 0; i < sizeof(marcas) / sizeof(marcas[0]); i++) {
        if (!str_igual_sem_caixa(t, marcas[i].nome)) continue;
        if (marcas[i].b == 0xFE) {
            juntar(lista, n, max, B_MUNDO);
        } else if (marcas[i].b == 0xFD) {
            juntar(lista, n, max, B_EUA);
            juntar(lista, n, max, B_EUROPA);
        } else if (marcas[i].b == 0xFC) {
            juntar(lista, n, max, B_JAPAO);
            juntar(lista, n, max, B_EUA);
        } else {
            juntar(lista, n, max, marcas[i].b);
        }
        return;
    }
}

/* palavras dentro de () e [] do nome */
static u8 pelo_nome(const char *s, u8 *lista, u8 max)
{
    u8 n = 0, dentro = 0;
    const char *ini = s;
    for (; *s; s++) {
        if (*s == '(' || *s == '[') {
            dentro = 1;
            ini = s + 1;
        } else if (dentro && (*s == ',' || *s == ')' || *s == ']')) {
            while (*ini == ' ') ini++;
            marca(ini, (u8)(s - ini), lista, &n, max);
            ini = s + 1;
            if (*s != ',') dentro = 0;
        }
    }
    return n;
}

static u8 pelo_cabecalho(const u8 *c, u8 *lista, u8 max)
{
    u8 i, bits = 0, n = 0;
    for (i = 0; i < 3; i++) {
        u8 r = c[0x1F0 + i];
        if (r == 'J') bits |= 1;
        else if (r == 'U') bits |= 4;
        else if (r == 'E') bits |= 8;
        else if (r >= '0' && r <= '9') bits |= (u8)(r - '0');
        else if (r >= 'A' && r <= 'F') bits |= (u8)(r - 'A' + 10);
    }
    if ((bits & 13) == 13) {
        juntar(lista, &n, max, B_MUNDO);
        return n;
    }
    if (bits & 1) juntar(lista, &n, max, B_JAPAO);
    if (bits & 4) juntar(lista, &n, max, B_EUA);
    if (bits & 8) juntar(lista, &n, max, B_EUROPA);
    return n;
}

u8 bandeiras_do_jogo(const char *arquivo, const u8 *cab, u8 *lista, u8 max)
{
    u8 n = pelo_nome(arquivo, lista, max), tem[3] = {0, 0, 0}, i;
    if (!n) return pelo_cabecalho(cab, lista, max);
    for (i = 0; i < n; i++) {
        if (lista[i] == B_JAPAO) tem[0] = 1;
        if (lista[i] == B_EUA) tem[1] = 1;
        if (lista[i] == B_EUROPA) tem[2] = 1;
    }
    if (n == 3 && tem[0] && tem[1] && tem[2]) {
        lista[0] = B_MUNDO;
        n = 1;
    }
    return n;
}
