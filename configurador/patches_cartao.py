"""patches_cartao.py - patches de save dos jogos de um cartao.

Uso: python patches_cartao.py E:/ ROM1 ROM2 ...
Para cada ROM com SRAM no cabecalho, acha as escritas de byte na SRAM
(analisar_sram.py) e grava /TECTOY/PATCH/<pasta>/<nome sem extensao>.PAT,
que o lancador aplica na carga (lancador/main.c, comum/patches.c).

Formato .PAT (big-endian):
  0   "FPAT", versao (1), numero de escritas
  8   codigo do cartucho ($180, 14 bytes) e checksum ($18E): o lancador so
      aplica na mesma ROM
  24  versao 2 (jogo de mais de 2 MB): fim da faixa da SRAM que o $A130F1
      troca com a ROM (long) e um long livre
  32  versao 3 (EEPROM): bits do SCL, do SDA escrito e do SDA lido, 1 se so
      o byte impar chega ao chip, bits de endereco (7, 8 ou 16), um byte
      livre, tamanho - 1 e pagina - 1 (words) e 6 bytes livres
  24/32  por escrita: endereco (long), word original (para conferir) e o
      descritor de 16 bytes do linha_a.s. Operacoes 17 e 18: disparo de DMA
      (analisar_dma.py), o move.w ou move.l que o linha_a.s faz com o Z80
      parado. 19 e 20: escrita de word ou long na SRAM, que so avisa o vigia
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import analisar_sram as analise  # noqa: E402
import descritor  # noqa: E402
import analisar_dma  # noqa: E402
import eeprom  # noqa: E402

EXTENSOES = ('.bin', '.md', '.gen', '.smd')
MAX_ESCRITAS = 360                  # cabe em 8 KB no lancador


BANCO = 0xA130F1


def situacao(rom):
    """(tipo, escritas de byte, de word, no $A130F1, fim da faixa trocada, Eeprom)
    tipo: patch, banco (mais de 2 MB), word (sem escrita de byte), eeprom, sem"""
    ee = eeprom.detectar(rom[:0x200])
    if ee:
        if not ee.suportado:
            return 'eeprom', [], [], [], 0, ee
        escritas, words = analise.analisar_eeprom(rom)
        return 'eeprom', sorted(escritas), sorted(words), [], 0, ee
    s = analise.faixa_sram(rom)
    if not s:
        return 'sem', [], [], [], 0, None
    if s[1] - s[0] < 16:
        return 'eeprom', [], [], [], 0, None
    r = analise.analisar(rom)
    escritas, words = sorted(r['escritas']), sorted(r['words'])
    if len(rom) > 0x200000 and s[0] < len(rom):
        trocas = sorted(analise.analisar_faixa(rom, BANCO, BANCO, exato=True))
        return 'banco', escritas, words, trocas, ((s[1] | 1) + 4) & ~3, None
    return ('patch' if escritas else 'word'), escritas, words, [], 0, None


def disparos_dma(rom):
    """disparos de DMA que precisam do gancho: o Z80 do jogo le a ROM pelo
    banco e a funcao do disparo nao para o Z80 (nos outros, o gancho so
    gastaria tempo a cada DMA)"""
    if not analisar_dma.z80_usa_banco(rom):
        return []
    disparos, protegidas = analisar_dma.analisar(rom)
    return sorted({d[0] for d in disparos if d[2] not in protegidas})


def gerar(rom, enderecos, trocas=(), banco_fim=0, dma=(), words=(), ee=None):
    """bytes do .PAT e quantas escritas ficaram de fora. dma: enderecos das
    instrucoes que disparam DMA (o lancador para o Z80 durante elas);
    words: escritas de word na SRAM; ee: o EEPROM que o lancador imita"""
    corpo, n, fora = b'', 0, 0
    de_byte = set(enderecos) | set(trocas)
    lista = [(end, descritor.descrever_dma) for end in set(dma) - de_byte] + \
        [(end, descritor.descrever) for end in de_byte] + \
        [(end, descritor.descrever_word) for end in set(words) - de_byte - set(dma)]
    for end, descrever in sorted(lista):
        r = descrever(descritor.words(rom, end))
        if r is None or n >= MAX_ESCRITAS:
            fora += 1
            continue
        desc = r[0]
        if end in trocas:
            desc = bytes([descritor.BANCO]) + desc[1:]
        corpo += struct.pack('>IH', end, int.from_bytes(rom[end:end + 2], 'big')) + desc
        n += 1
    versao = 3 if ee else 2 if banco_fim else 1
    cab = b'FPAT' + struct.pack('>HH', versao, n) + rom[0x180:0x18E] + rom[0x18E:0x190]
    if versao >= 2:
        cab += struct.pack('>II', banco_fim, 0)
    if ee:
        cab += ee.cabecalho_pat()
    return cab + corpo, fora


def main():
    raiz, pastas = sys.argv[1], sys.argv[2:]
    for pasta in pastas:
        origem = os.path.join(raiz, 'TECTOY', 'ROM', pasta)
        destino = os.path.join(raiz, 'TECTOY', 'PATCH', pasta)
        for arq in sorted(os.listdir(origem)):
            nome, ext = os.path.splitext(arq)
            if ext.lower() not in EXTENSOES:
                continue
            rom = analise.carregar(os.path.join(origem, arq))
            tipo, escritas, words, trocas, fim, ee = situacao(rom)
            dma = disparos_dma(rom)
            if ee and not ee.suportado:
                escritas = words = []
            if not (escritas or words or trocas or dma):
                if tipo != 'sem':
                    print('%-6s %-32s %s' % (pasta, nome, tipo))
                continue
            dados, fora = gerar(rom, escritas, trocas, fim, dma, words, ee if ee and ee.suportado else None)
            os.makedirs(destino, exist_ok=True)
            open(os.path.join(destino, nome + '.PAT'), 'wb').write(dados)
            print('%-6s %-32s %d escritas, %d de word, %d DMA%s' % (
                pasta, nome, len(escritas), len(words), len(dma), ' (%d sem suporte)' % fora if fora else ''))


if __name__ == '__main__':
    main()
