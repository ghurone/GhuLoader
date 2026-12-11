"""cap.py - arquivo de capa do lancador (.CAP), pronto para a VRAM.

Formato (words big-endian, como o 68000 le):
  0   "FITA"
  4   versao (2), tipo (0 capa, 1 tela do jogo, 2 tela de titulo),
      largura e altura em blocos de 8x8
  8   numero de paletas (3), 0
  10  paletas x 16 cores do Mega Drive (a cor 0 nao e usada)
  ... mapa: 1 byte por bloco (qual paleta), completado ate par
  ... blocos: 32 bytes cada (4 bits por pixel, cores 1-15)
A versao 1 nao tinha o byte 8: eram sempre 2 paletas a partir do 8.

Uso: python cap.py imagem.png saida.CAP [capa|tela|titulo]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capa  # noqa: E402

TIPOS = {'capa': (0, 104, 144), 'tela': (1, 104, 72), 'titulo': (2, 104, 72)}


def cor_md(rgb):
    r, g, b = (capa.NIVEIS.index(c) for c in rgb)
    return (b << 9) | (g << 5) | (r << 1)


def gerar(imagem, tipo='capa'):
    return gerar_com_previa(imagem, tipo)[0]


def gerar_com_previa(imagem, tipo='capa'):
    """(bytes do .CAP, imagem PIL como fica no console)"""
    codigo, larg, alt = TIPOS[tipo]
    paletas, escolha, final = capa.converter(imagem, larg, alt)
    bx, by = larg // 8, alt // 8
    out = bytearray(b'FITA') + bytes([2, codigo, bx, by, len(paletas), 0])
    for pal in paletas:
        cores = [0] + [cor_md(c) for c in pal]
        cores += [cores[1]] * (16 - len(cores))
        for c in cores:
            out += c.to_bytes(2, 'big')
    mapa = bytes(escolha[ty][tx] for ty in range(by) for tx in range(bx))
    out += mapa + (b'\0' if len(mapa) & 1 else b'')
    px = final.load()
    for ty in range(by):
        for tx in range(bx):
            pal = paletas[escolha[ty][tx]]
            for y in range(8):
                linha = 0
                for x in range(8):
                    linha = (linha << 4) | (pal.index(px[tx * 8 + x, ty * 8 + y]) + 1)
                out += linha.to_bytes(4, 'big')
    return bytes(out), final


def main():
    imagem, saida = sys.argv[1], sys.argv[2]
    tipo = sys.argv[3] if len(sys.argv) > 3 else 'capa'
    dados = gerar(imagem, tipo)
    open(saida, 'wb').write(dados)
    print(saida, len(dados), 'bytes')


if __name__ == '__main__':
    main()
