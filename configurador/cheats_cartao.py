"""cheats_cartao.py - listas de cheats dos jogos de um cartao, do libretro.

Uso: python cheats_cartao.py E:/ ROM1 ROM2 ...
Para cada ROM em /TECTOY/ROM/<pasta>, junta os arquivos .cht do jogo no
libretro-database (Game Genie e Action Replay), decodifica os codigos e grava
/TECTOY/CHEATS/<pasta>/<nome sem extensao>.CHT. Os cheats ja ligados num
.CHT antigo continuam ligados.

Formato .CHT (big-endian, ate 4 KB, lido pelo lancador/cheats.c):
  0   "FCHT", versao (1), numero de cheats (ate 128)
  8   16 bytes: um bit por cheat ligado (0x80 do byte 0 = cheat 0)
  24  por cheat: n de codigos (+$80 se veio de Action Replay), tamanho
      da descricao, descricao UTF-8,
      completada ate par; depois os codigos, 6 bytes cada:
      tipo << 24 | endereco, valor
      tipo 0 ROM word, 1 ROM byte, 2 RAM word, 3 RAM byte
"""
import json
import os
import re
import struct
import sys
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capas_cartao as capas  # noqa: E402

REPO = 'libretro/libretro-database'
PASTA_DB = 'cht/Sega - Mega Drive - Genesis/'
CACHE = os.path.join(capas.CACHE, 'cht')
GENIE = 'ABCDEFGHJKLMNPRSTVWXYZ0123456789'
MAX_BYTES = 4096
MAX_CHEATS = 128
MAX_CODIGOS = 8
ROM_WORD, ROM_BYTE, RAM_WORD, RAM_BYTE = range(4)


def lista_db():
    os.makedirs(CACHE, exist_ok=True)
    arq = os.path.join(CACHE, 'arvore_db.json')
    if not os.path.exists(arq):
        url = 'https://api.github.com/repos/%s/git/trees/master?recursive=1' % REPO
        open(arq, 'wb').write(urllib.request.urlopen(url, timeout=90).read())
    arvore = json.load(open(arq, encoding='utf-8'))['tree']
    return [t['path'][len(PASTA_DB):-4] for t in arvore
            if t['path'].startswith(PASTA_DB) and t['path'].endswith('.cht')]


def baixar(nome):
    local = os.path.join(CACHE, nome + '.cht')
    if not os.path.exists(local):
        url = 'https://raw.githubusercontent.com/%s/master/%s' % (
            REPO, urllib.parse.quote(PASTA_DB + nome + '.cht'))
        open(local, 'wb').write(urllib.request.urlopen(url, timeout=60).read())
    return open(local, encoding='utf-8', errors='replace').read()


def ler_cht(texto):
    """[(descricao, codigo)] na ordem do arquivo"""
    campos = dict(re.findall(r'^\s*(cheat\d+_\w+)\s*=\s*"?(.*?)"?\s*$', texto, re.M))
    m = re.search(r'^\s*cheats\s*=\s*"?(\d+)', texto, re.M)
    n = int(m.group(1)) if m else 0
    return [(campos.get('cheat%d_desc' % i, '').strip(), campos.get('cheat%d_code' % i, '').strip())
            for i in range(n)]


def game_genie(cod):
    """'ABLT-CA9Y' -> (endereco, valor) pelo formato do Genie do Mega Drive"""
    n = [GENIE.index(c) for c in cod.replace('-', '')]
    end = ((n[3] & 0xF) << 20 | (n[4] >> 1) << 16 | (n[1] & 3) << 14 | n[2] << 9 |
           (n[3] >> 4) << 8 | (n[6] & 7) << 5 | n[7])
    valor = ((n[5] & 1) << 15 | (n[6] >> 3) << 13 | (n[4] & 1) << 12 | (n[5] >> 1) << 8 |
             n[0] << 3 | n[1] >> 2)
    return end, valor


def eh_game_genie(cod):
    """'ABLT-CA9Y': 8 letras do Genie com traco (sem traco, 8 digitos
    hexadecimais seriam um Action Replay de byte)"""
    cod = cod.strip().upper()
    return (re.fullmatch(r'[A-Z0-9]{4}-?[A-Z0-9]{4}', cod) is not None and
            all(c in GENIE for c in cod.replace('-', '')) and
            ('-' in cod or not re.fullmatch(r'[0-9A-F]{8}', cod)))


def decodificar(cod):
    """um codigo -> lista de (tipo, endereco, valor); [] se nao der"""
    cod = cod.strip().upper()
    if eh_game_genie(cod):
        end, valor = game_genie(cod)
        return [(ROM_WORD, end, valor)] if not end & 1 else []
    m = re.fullmatch(r'([0-9A-F]{6}):?([0-9A-F]{2}|[0-9A-F]{4})', cod)
    if not m:
        return []
    end, valor, byte = int(m.group(1), 16), int(m.group(2), 16), len(m.group(2)) == 2
    if end >= 0xE00000:
        end |= 0xFF0000
        if byte:
            return [(RAM_BYTE, end, valor)]
        if end & 1:     # word em endereco impar: dois bytes
            return [(RAM_BYTE, end, valor >> 8), (RAM_BYTE, end + 1, valor & 0xFF)]
        return [(RAM_WORD, end, valor)]
    if end < 0x400000:
        if byte or end & 1:
            return [(ROM_BYTE, end, valor & 0xFF)] if byte else \
                   [(ROM_BYTE, end, valor >> 8), (ROM_BYTE, end + 1, valor & 0xFF)]
        return [(ROM_WORD, end, valor)]
    return []


def titulo(nome):
    return re.sub(r'\s*\([^)]*\)', '', nome).strip().lower()


def cheats_do_jogo(caminho, nomes):
    """junta os .cht com o mesmo titulo do melhor candidato; Action Replay
    primeiro (vidas, aneis), depois Game Genie"""
    melhor = capas.achar_rom(caminho, nomes)
    if not melhor:
        return None, []
    if not capas.nome_no_intro(caminho):
        # so pelo nome: sem abreviacao, para nao pegar codigos de outro jogo
        base, _ = capas.separar(os.path.splitext(os.path.basename(caminho))[0])
        if not set(capas.palavras(base)) <= set(capas.palavras(titulo(melhor))):
            return None, []
    arquivos = [n for n in nomes if titulo(n) == titulo(melhor)]
    _, regioes = capas.separar(capas.nome_no_intro(caminho) or os.path.basename(caminho))

    def ordem(n):
        regiao_ok = not regioes or any(r in n.lower() for r in regioes)
        return ('action replay' not in n.lower(), n != melhor, not regiao_ok, n)
    lista, vistos = [], set()
    for arq in sorted(arquivos, key=ordem):
        for desc, cod in ler_cht(baixar(arq)):
            codigos = []
            for parte in cod.split('+'):
                codigos += decodificar(parte) if parte else []
            if not desc or not codigos or len(codigos) > MAX_CODIGOS or (desc, cod) in vistos:
                continue
            vistos.add((desc, cod))
            lista.append((desc, codigos, not any(eh_game_genie(p) for p in cod.split('+'))))
    return melhor, lista


def gerar(cheats, ligados=()):
    corpo, n = bytearray(), 0
    mapa = bytearray(16)
    for desc, codigos, action_replay in cheats[:MAX_CHEATS]:
        d = desc.encode('utf-8')[:60]
        reg = bytearray([len(codigos) | (0x80 if action_replay else 0), len(d)]) + d + (b'\0' if len(d) & 1 else b'')
        for tipo, end, valor in codigos:
            reg += struct.pack('>IH', tipo << 24 | end, valor)
        if 24 + len(corpo) + len(reg) > MAX_BYTES:
            break
        if desc in ligados:
            mapa[n >> 3] |= 0x80 >> (n & 7)
        corpo += reg
        n += 1
    return b'FCHT' + struct.pack('>HH', 1, n) + bytes(mapa) + bytes(corpo)


def ler_ligados(caminho):
    """descricoes ligadas num .CHT que ja existe"""
    try:
        d = open(caminho, 'rb').read()
    except OSError:
        return set()
    if d[:4] != b'FCHT':
        return set()
    n, p, ligados = struct.unpack('>H', d[6:8])[0], 24, set()
    for i in range(n):
        nc, td = d[p] & 0x7F, d[p + 1]
        desc = d[p + 2:p + 2 + td].decode('utf-8', 'replace')
        if d[8 + (i >> 3)] & (0x80 >> (i & 7)):
            ligados.add(desc)
        p += 2 + td + (td & 1) + 6 * nc
    return ligados


def main():
    raiz, pastas = sys.argv[1], sys.argv[2:]
    nomes = lista_db()
    for pasta in pastas:
        origem = os.path.join(raiz, 'TECTOY', 'ROM', pasta)
        destino = os.path.join(raiz, 'TECTOY', 'CHEATS', pasta)
        os.makedirs(destino, exist_ok=True)
        for arq in sorted(os.listdir(origem)):
            nome, ext = os.path.splitext(arq)
            if ext.lower() not in capas.EXTENSOES:
                continue
            jogo, lista = cheats_do_jogo(os.path.join(origem, arq), nomes)
            if not lista:
                print('%-6s %-32s sem cheats no libretro' % (pasta, nome))
                continue
            saida = os.path.join(destino, nome + '.CHT')
            dados = gerar(lista, ler_ligados(saida))
            open(saida, 'wb').write(dados)
            print('%-6s %-32s %3d cheats  %s' % (pasta, nome, struct.unpack('>H', dados[6:8])[0], jogo))


if __name__ == '__main__':
    main()
