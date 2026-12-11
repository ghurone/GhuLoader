"""gerar_c.py - grava a fonte Fita em C para o lancador.

Uso: python gerar_c.py [saida.c]      (padrao: ../lancador/fita_dados.c)

So precisa rodar quando o desenho da fonte mudar em fonte_fita.py; o
lancador compila o fita_dados.c que fica no repositorio. Sao tres fontes:
texto (negrito, 12 linhas), titulo (24 linhas) e fina (letras dos botoes),
indexadas pelo codigo Latin-1.
"""
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
import fonte_fita as ff  # noqa: E402


def tabela(tipo, nome, valores, por_linha, fmt):
    linhas = ['static const %s %s[%d] = {' % (tipo, nome, len(valores))]
    for i in range(0, len(valores), por_linha):
        linhas.append('    ' + ','.join(fmt % v for v in valores[i:i + por_linha]) + ',')
    linhas.append('};')
    return linhas


def emitir(nome, fonte, linhas):
    larguras = [0] * 256
    inicio = [0xFFFF] * 256
    bytes_linha = 2 if max(len(g[0]) for g in fonte.values()) > 8 else 1
    dados = []
    for ch, g in sorted(fonte.items(), key=lambda kv: ord(kv[0])):
        cod = ord(ch)
        if cod > 255:
            continue
        larguras[cod] = len(g[0])
        inicio[cod] = len(dados)
        for linha in g:
            v = 0
            for x, b in enumerate(linha):
                if b:
                    v |= 1 << (bytes_linha * 8 - 1 - x)
            if bytes_linha == 2:
                dados += [v >> 8, v & 0xFF]
            else:
                dados.append(v)
    out = tabela('u8', nome + '_larg', larguras, 32, '%d')
    out += tabela('u16', nome + '_ini', inicio, 16, '%d')
    out += tabela('u8', nome + '_bits', dados, 16, '0x%02X')
    out.append('const Fonte fonte_%s = {%s_larg, %s_ini, %s_bits, %d, %d};' %
               (nome, nome, nome, nome, linhas, bytes_linha))
    return '\n'.join(out)


def main():
    saida = sys.argv[1] if len(sys.argv) > 1 else os.path.join(AQUI, '..', 'lancador', 'fita_dados.c')
    partes = ['/* fita_dados.c - fonte Fita (texto, titulo e fina). Gerado por\n'
              ' * configurador/gerar_c.py a partir de fonte_fita.py. */',
              '#include "texto.h"',
              emitir('texto', ff.fonte('negrito'), ff.ALTURA),
              emitir('titulo', ff.titulo(), ff.ALTURA * 2),
              emitir('fina', ff.fonte('normal'), ff.ALTURA)]
    with open(saida, 'w', encoding='ascii', newline='\n') as f:
        f.write('\n\n'.join(partes) + '\n')
    print(saida)


if __name__ == '__main__':
    main()
