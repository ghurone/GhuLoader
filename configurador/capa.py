"""capa.py - converte uma capa (PNG/JPG) para o formato do Mega Drive.

A capa vira 13x18 blocos de 8x8 (104x144 pixels) com tres paletas de 15
cores do Mega Drive (9 bits); a quarta paleta e do menu. Cada bloco escolhe
a paleta que o reproduz com menos erro, como o VDP exige (paleta por bloco,
nao por pixel).
"""
from PIL import Image

LARGURA, ALTURA = 104, 144
NIVEIS = [0, 36, 73, 109, 146, 182, 219, 255]   # 3 bits por canal


def nivel_md(v):
    return min(NIVEIS, key=lambda n: abs(n - v))


def cor_md(rgb):
    return tuple(nivel_md(c) for c in rgb)


def _paleta_15(pixels):
    """15 cores do Mega Drive que representam bem os pixels"""
    amostra = Image.new('RGB', (len(pixels), 1))
    amostra.putdata(pixels)
    q = amostra.quantize(colors=15, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:45]
    cores = []
    for i in range(0, 45, 3):
        c = cor_md(pal[i:i + 3])
        if c not in cores:
            cores.append(c)
    return cores


def _imagem_paleta(cores):
    p = Image.new('P', (1, 1))
    lista = []
    for c in cores:
        lista += list(c)
    lista += list(cores[0]) * (256 - len(cores))
    p.putpalette(lista)
    return p


def _erro(a, b):
    return sum((x - y) ** 2 for pa, pb in zip(a, b) for x, y in zip(pa, pb))


def converter(caminho_ou_imagem, largura=LARGURA, altura=ALTURA, n_paletas=3):
    """-> (paletas[2] de cores RGB, paleta_do_bloco[linhas][colunas], imagem RGB final).
    Capa em pe: 104x144. Tela de jogo ou de titulo (320x224): 104x72."""
    img = caminho_ou_imagem if isinstance(caminho_ou_imagem, Image.Image) else Image.open(caminho_ou_imagem)
    img = img.convert('RGB').resize((largura, altura), Image.Resampling.LANCZOS)
    bx, by = largura // 8, altura // 8
    blocos = {}
    for ty in range(by):
        for tx in range(bx):
            blocos[tx, ty] = img.crop((tx * 8, ty * 8, tx * 8 + 8, ty * 8 + 8))

    # familias de blocos (k-means pela cor media), comecando pelo brilho
    medias = {k: tuple(sum(c) / 64 for c in zip(*b.getdata())) for k, b in blocos.items()}
    claros = sorted(medias, key=lambda k: sum(medias[k]))
    centros = [medias[claros[int((i + 0.5) * len(claros) / n_paletas)]] for i in range(n_paletas)]
    for _ in range(10):
        grupos = [[] for _ in range(n_paletas)]
        for k, m in medias.items():
            d = [sum((a - b) ** 2 for a, b in zip(m, c)) for c in centros]
            grupos[d.index(min(d))].append(k)
        centros = [tuple(sum(medias[k][i] for k in g) / max(len(g), 1) for i in range(3)) if g else centros[n]
                   for n, g in enumerate(grupos)]
    paletas = []
    for g in grupos:
        pixels = [p for k in (g or list(blocos)) for p in blocos[k].getdata()]
        paletas.append(_paleta_15(pixels))
    imagens_pal = [_imagem_paleta(p) for p in paletas]

    final = Image.new('RGB', (largura, altura))
    escolha = [[0] * bx for _ in range(by)]
    for (tx, ty), b in blocos.items():
        melhor = None
        for n, ip in enumerate(imagens_pal):
            q = b.quantize(palette=ip, dither=Image.Dither.FLOYDSTEINBERG).convert('RGB')
            e = _erro(list(b.getdata()), list(q.getdata()))
            if melhor is None or e < melhor[0]:
                melhor = (e, n, q)
        escolha[ty][tx] = melhor[1]
        final.paste(melhor[2], (tx * 8, ty * 8))
    return paletas, escolha, final
