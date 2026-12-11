"""fonte_fita.py - a fonte "Fita" do lancador: proporcional, com acentos.

Cada letra ocupa 12 linhas:
  0-1   acentos das maiusculas
  2-3   acentos das minusculas (e ascendentes a partir da 3)
  3-9   altura das maiusculas (7 linhas); minusculas da 5 a 9
  10-11 descendentes
A linha de base fica entre a 9 e a 10. Desenhos com '#' e '.', a partir da
linha 3. Os acentos sao montados sobre a letra base.

Variantes: negrito (soma a letra deslocada 1 pixel; e o peso do texto na
TV) e titulo (Scale2x do negrito, que arredonda as diagonais em vez de so
dobrar os pixels). Letras com vaos de 1 pixel (M N W m w 0 Q) sao mais
largas para o vao nao fechar no negrito.
"""

ALTURA = 12
LINHA_TOPO = 3

# letra: linhas a partir da 3 (ate 9 linhas: maiuscula 3-9, descendente 10-11)
_DESENHOS = {
    'A': ".###. #...# #...# ##### #...# #...# #...#",
    'B': "####. #...# #...# ####. #...# #...# ####.",
    'C': ".###. #...# #.... #.... #.... #...# .###.",
    'D': "###.. #..#. #...# #...# #...# #..#. ###..",
    'E': "##### #.... #.... ####. #.... #.... #####",
    'F': "##### #.... #.... ####. #.... #.... #....",
    'G': ".###. #...# #.... #..## #...# #...# .####",
    'H': "#...# #...# #...# ##### #...# #...# #...#",
    'I': "### .#. .#. .#. .#. .#. ###",
    'J': "...## ....# ....# ....# #...# #...# .###.",
    'K': "#...# #..#. #.#.. ##... #.#.. #..#. #...#",
    'L': "#.... #.... #.... #.... #.... #.... #####",
    'M': "#.....# ##...## #.#.#.# #..#..# #.....# #.....# #.....#",
    'N': "#....# ##...# #.#..# #..#.# #...## #....# #....#",
    'O': ".###. #...# #...# #...# #...# #...# .###.",
    'P': "####. #...# #...# ####. #.... #.... #....",
    'Q': ".####. #....# #....# #....# #..#.# #...#. .###.#",
    'R': "####. #...# #...# ####. #.#.. #..#. #...#",
    'S': ".###. #...# #.... .###. ....# #...# .###.",
    'T': "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
    'U': "#...# #...# #...# #...# #...# #...# .###.",
    'V': "#...# #...# #...# #...# .#.#. .#.#. ..#..",
    'W': "#.....# #.....# #.....# #..#..# #..#..# #.#.#.# .#...#.",
    'X': "#...# #...# .#.#. ..#.. .#.#. #...# #...#",
    'Y': "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..",
    'Z': "##### ....# ...#. ..#.. .#... #.... #####",

    'a': "..... ..... .###. ....# .#### #...# .####",
    'b': "#.... #.... ####. #...# #...# #...# ####.",
    'c': "..... ..... .###. #.... #.... #.... .###.",
    'd': "....# ....# .#### #...# #...# #...# .####",
    'e': "..... ..... .###. #...# ##### #.... .###.",
    'f': "..##. .#... ####. .#... .#... .#... .#...",
    'g': "..... ..... .#### #...# #...# #...# .#### ....# .###.",
    'h': "#.... #.... ####. #...# #...# #...# #...#",
    'i': "# . # # # # #",
    'j': "..# ... ..# ..# ..# ..# ..# ..# ##.",
    'k': "#... #... #..# #.#. ##.. #.#. #..#",
    'l': "#. #. #. #. #. #. .#",
    'm': "....... ....... ######. #..#..# #..#..# #..#..# #..#..#",
    'n': "..... ..... ####. #...# #...# #...# #...#",
    'o': "..... ..... .###. #...# #...# #...# .###.",
    'p': "..... ..... ####. #...# #...# #...# ####. #.... #....",
    'q': "..... ..... .#### #...# #...# #...# .#### ....# ....#",
    'r': ".... .... #.## ##.. #... #... #...",
    's': "..... ..... .#### #.... .###. ....# ####.",
    't': ".... .#.. ###. .#.. .#.. .#.. ..##",
    'u': "..... ..... #...# #...# #...# #...# .####",
    'v': "..... ..... #...# #...# .#.#. .#.#. ..#..",
    'w': "....... ....... #.....# #..#..# #..#..# #..#..# .##.##.",
    'x': "..... ..... #...# .#.#. ..#.. .#.#. #...#",
    'y': "..... ..... #...# #...# #...# #...# .#### ....# .###.",
    'z': "..... ..... ##### ...#. ..#.. .#... #####",

    '0': ".####. #....# #...## #..#.# #.#..# ##...# .####.",
    '1': "..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.",
    '2': ".###. #...# ....# ..##. .#... #.... #####",
    '3': ".###. #...# ....# ..##. ....# #...# .###.",
    '4': "...#. ..##. .#.#. #..#. ##### ...#. ...#.",
    '5': "##### #.... ####. ....# ....# #...# .###.",
    '6': ".###. #.... #.... ####. #...# #...# .###.",
    '7': "##### ....# ...#. ..#.. ..#.. ..#.. ..#..",
    '8': ".###. #...# #...# .###. #...# #...# .###.",
    '9': ".###. #...# #...# .#### ....# ....# .###.",

    ' ': "... ... ... ... ... ... ...",
    '!': "# # # # # . #",
    '"': "#.# #.#",
    "'": "# #",
    '#': "..... .#.#. ##### .#.#. ##### .#.#. .....",
    '%': "##..# ##.#. ...#. ..#.. .#... .#.## #..##",
    '&': ".##.. #..#. .##.. .#... #.#.# #..#. .##.#",
    '(': ".# #. #. #. #. #. .#",
    ')': "#. .# .# .# .# .# #.",
    '*': "... #.# .#. #.# ...",
    '+': "..... ..#.. ..#.. ##### ..#.. ..#.. .....",
    ',': ".. .. .. .. .. .# .# #.",
    '-': "... ... ... ### ... ... ...",
    '.': ". . . . . # #",
    # reticencias (U+0085): pontos de 2x2 bem separados, para nao virar
    # um traco na TV
    '': "......... ......... ......... ......... ......... #...#...# #...#...#",
    '/': "..# ..# .#. .#. .#. #.. #..",
    ':': ". . # . . # .",
    ';': ".. .. .# .. .. .# .# #.",
    '<': ".... ...# .##. #... .##. ...# ....",
    '=': ".... .... #### .... #### .... ....",
    '>': ".... #... .##. ...# .##. #... ....",
    '?': ".###. #...# ....# ..##. ..#.. ..... ..#..",
    '@': ".###. #...# #.### #.#.# #.### #.... .####",
    '[': "## #. #. #. #. #. ##",
    ']': "## .# .# .# .# .# ##",
    '_': "..... ..... ..... ..... ..... ..... ..... #####",
    '|': "# # # # # # # #",
}

# acentos: desenhados para uma letra de largura 5, centrados na coluna 2
_ACENTOS = {
    'agudo':      ["...#.", "..#.."],
    'grave':      [".#...", "..#.."],
    'circunflexo': ["..#..", ".#.#."],
    'til':        [".##.#", "#.##."],
    'trema':      [".....", ".#.#."],
}

_ACENTUADAS = {
    'á': ('a', 'agudo'), 'à': ('a', 'grave'), 'â': ('a', 'circunflexo'), 'ã': ('a', 'til'),
    'é': ('e', 'agudo'), 'ê': ('e', 'circunflexo'), 'í': ('i', 'agudo'),
    'ó': ('o', 'agudo'), 'ô': ('o', 'circunflexo'), 'õ': ('o', 'til'),
    'ú': ('u', 'agudo'), 'ü': ('u', 'trema'),
    'Á': ('A', 'agudo'), 'À': ('A', 'grave'), 'Â': ('A', 'circunflexo'), 'Ã': ('A', 'til'),
    'É': ('E', 'agudo'), 'Ê': ('E', 'circunflexo'), 'Í': ('I', 'agudo'),
    'Ó': ('O', 'agudo'), 'Ô': ('O', 'circunflexo'), 'Õ': ('O', 'til'),
    'Ú': ('U', 'agudo'), 'Ü': ('U', 'trema'),
}


def _grade(desenho):
    linhas = desenho.split()
    larg = max(len(l) for l in linhas)
    g = [[0] * larg for _ in range(ALTURA)]
    for i, l in enumerate(linhas):
        for x, c in enumerate(l):
            if c == '#':
                g[LINHA_TOPO + i][x] = 1
    return g


def _acentuar(base, acento, maiuscula):
    g = [linha[:] for linha in base]
    larg = len(g[0])
    if larg < 5:                      # i: alarga para caber o acento
        desl = (5 - larg) // 2
        g = [[0] * desl + linha + [0] * (5 - larg - desl) for linha in g]
        larg = 5
        if not maiuscula:
            for x in range(larg):
                g[3][x] = 0           # tira o pingo do i
    y0 = 0 if maiuscula else 2
    for dy, linha in enumerate(_ACENTOS[acento]):
        for x, c in enumerate(linha):
            if c == '#':
                g[y0 + dy][x + (larg - 5) // 2] = 1
    return g


def _cedilha(base):
    g = [linha[:] for linha in base]
    meio = len(g[0]) // 2
    g[10][meio] = 1
    g[11][meio - 1] = 1
    return g


def fonte(peso='normal'):
    """dicionario caractere -> grade ALTURA x largura (0/1).
    No negrito so a letra base engrossa: o acento fica fino por cima."""
    base = {c: _grade(d) for c, d in _DESENHOS.items()}
    if peso == 'negrito':
        base = {c: negrito(g) for c, g in base.items()}
    g = dict(base)
    for c, (b, acento) in _ACENTUADAS.items():
        g[c] = _acentuar(base[b], acento, b.isupper())
    g['ç'] = _cedilha(base['c'])
    g['Ç'] = _cedilha(base['C'])
    return g


def glifos():
    return fonte('normal')


def negrito(grade):
    larg = len(grade[0])
    return [[(linha[x] if x < larg else 0) | (linha[x - 1] if x > 0 else 0)
             for x in range(larg + 1)] for linha in grade]


def scale2x(grade):
    """EPX/Scale2x: dobra o tamanho arredondando as diagonais"""
    alt, larg = len(grade), len(grade[0])

    def p(x, y):
        return grade[y][x] if 0 <= x < larg and 0 <= y < alt else 0
    out = [[0] * (larg * 2) for _ in range(alt * 2)]
    for y in range(alt):
        for x in range(larg):
            e, a, b, c, d = p(x, y), p(x, y - 1), p(x + 1, y), p(x - 1, y), p(x, y + 1)
            e0 = a if (c == a and c != d and a != b) else e
            e1 = b if (a == b and a != c and b != d) else e
            e2 = c if (d == c and d != b and c != a) else e
            e3 = d if (b == d and b != a and d != c) else e
            out[2 * y][2 * x], out[2 * y][2 * x + 1] = e0, e1
            out[2 * y + 1][2 * x], out[2 * y + 1][2 * x + 1] = e2, e3
    return out


def _ponto_menor(grade, linhas):
    """pingo do i/j no titulo: 2x2 no centro da haste, em vez de 4x2"""
    cols = [x for y in linhas for x, v in enumerate(grade[y]) if v]
    if not cols:
        return grade
    meio = (min(cols) + max(cols) + 1) // 2
    for y in linhas:
        grade[y] = [0] * len(grade[y])
        grade[y][meio - 1] = grade[y][meio] = 1
    return grade


_RETICENCIAS_TITULO = ". . . . . . #..#..#"


def titulo():
    """fonte do titulo: Scale2x do negrito, com o pingo do i e do j menor"""
    t = {c: scale2x(g) for c, g in fonte('negrito').items()}
    for c in 'ij':
        _ponto_menor(t[c], (2 * LINHA_TOPO, 2 * LINHA_TOPO + 1))
    # reticencias: no dobro, 1 pixel de vao ja vira 2 (e cabe em 16 de largura)
    t[''] = scale2x(negrito(_grade(_RETICENCIAS_TITULO)))
    return t


def largura_texto(texto, fonte, espaco=1):
    return sum(len(fonte.get(c, fonte['?'])[0]) + espaco for c in texto) - espaco


def desenhar(destino, x, y, texto, fonte, cor, espaco=1):
    """destino: funcao (x, y, cor). Devolve o x final."""
    for c in texto:
        g = fonte.get(c, fonte['?'])
        for gy, linha in enumerate(g):
            for gx, v in enumerate(linha):
                if v:
                    destino(x + gx, y + gy, cor)
        x += len(g[0]) + espaco
    return x
