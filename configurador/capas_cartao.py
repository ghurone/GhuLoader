"""capas_cartao.py - gera as capas (.CAP) dos jogos de um cartao, do libretro.

Uso: python capas_cartao.py E:/ ROM1 ROM2 ... [--tipo capa|tela|titulo]
Para cada ROM em /TECTOY/ROM/<pasta>, acha o jogo no acervo do libretro
pelo nome do arquivo, baixa a imagem (com cache) e grava
/TECTOY/CAPAS/<pasta>/<nome sem extensao>.CAP.
"""
import json
import os
import re
import sys
import urllib.parse
import urllib.request
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cap  # noqa: E402

REPO = 'libretro-thumbnails/Sega_-_Mega_Drive_-_Genesis'
PASTA_TIPO = {'capa': 'Named_Boxarts', 'tela': 'Named_Snaps', 'titulo': 'Named_Titles'}
# cache das imagens e listas baixadas: a pasta de cache de cada sistema
if os.name == 'nt':
    CACHE = os.path.join(os.environ.get('LOCALAPPDATA', os.path.expanduser('~')), 'Fita', 'cache')
elif sys.platform == 'darwin':
    CACHE = os.path.join(os.path.expanduser('~/Library/Caches'), 'Fita')
else:
    CACHE = os.path.join(os.environ.get('XDG_CACHE_HOME', os.path.expanduser('~/.cache')), 'fita')
EXTENSOES = ('.bin', '.md', '.gen', '.smd')
PNG = bytes([0x89]) + b'PNG'
REGIAO = [('brazil', 0), ('europe', 1), ('usa', 2), ('world', 2), ('japan', 5), ('korea', 8)]
EVITAR = ('beta', 'proto', 'virtual console', 'sega channel', 'mini', 'collection',
          'classics', 'smash pack', 'demo', 'sample', 'unl', 'pirate')


def palavras(s):
    return [p for p in re.split(r'[^a-z0-9]+', s.lower()) if p]


def lista_libretro():
    os.makedirs(CACHE, exist_ok=True)
    arq = os.path.join(CACHE, 'arvore.json')
    if not os.path.exists(arq):
        url = 'https://api.github.com/repos/%s/git/trees/master?recursive=1' % REPO
        open(arq, 'wb').write(urllib.request.urlopen(url, timeout=60).read())
    arvore = json.load(open(arq, encoding='utf-8'))['tree']
    return [t['path'] for t in arvore if t['path'].endswith('.png')]


# regiao no nome do arquivo: "(Japan)", "(J)", "(USA, Europe)", "[U]"...
SIGLAS = {'j': 'japan', 'jp': 'japan', 'japan': 'japan', 'u': 'usa', 'us': 'usa', 'usa': 'usa',
          'e': 'europe', 'eu': 'europe', 'europe': 'europe', 'b': 'brazil', 'br': 'brazil',
          'brazil': 'brazil', 'brasil': 'brazil', 'w': 'world', 'world': 'world'}


def separar(nome):
    """'Sonic (Japan) [!]' -> ('Sonic', {'japan'})"""
    marcas = re.findall(r'[\(\[]([^\)\]]*)[\)\]]', nome)
    base = re.sub(r'[\(\[][^\)\]]*[\)\]]', ' ', nome)
    regioes = set()
    for m in marcas:
        for p in re.split(r'[^a-z]+', m.lower()):
            if p in SIGLAS:
                regioes.add(SIGLAS[p])
            elif p in ('jue', 'ju', 'ue', 'je'):
                regioes |= {SIGLAS[c] for c in p}
    return base, regioes


def nota(rom, candidato, regioes_rom=()):
    """menor e melhor; None = nao serve"""
    base = re.sub(r'\([^)]*\)', ' ', candidato)
    extras = re.findall(r'\(([^)]*)\)', candidato.lower())
    p_rom, p_cand = palavras(rom), palavras(base)

    def presente(p):     # aceita abreviacao: "champ" casa com "championship"
        return p in p_cand or (len(p) >= 3 and any(c.startswith(p) for c in p_cand))
    if not p_rom or not all(presente(p) for p in p_rom):
        return None
    usadas = {c for c in p_cand for p in p_rom if c == p or (len(p) >= 3 and c.startswith(p))}
    sobra = set(p_cand) - usadas
    # numero ou algarismo romano a mais e outro jogo da serie
    n = len(sobra) + 15 * sum(1 for p in sobra if re.fullmatch(r'[0-9]+|i{1,3}|iv|vi{0,3}', p))
    reg = 6
    for r, v in REGIAO:
        if any(r in e for e in extras):
            reg = min(reg, -2 if r in regioes_rom else v)
    n += reg * 3
    if any(e in ' '.join(extras) for e in EVITAR):
        n += 20
    return n


def nota_melhor(rom, candidato, regioes_rom=()):
    """nomes duplos ("World Cup Soccer ~ World Championship Soccer"): vale o
    que casar melhor, com as regioes do nome inteiro"""
    extras = ' '.join('(%s)' % e for e in re.findall(r'\(([^)]*)\)', candidato))
    base = re.sub(r'\([^)]*\)', ' ', candidato)
    notas = [nota(rom, parte + ' ' + extras, regioes_rom) for parte in base.split('~')]
    notas = [n for n in notas if n is not None]
    return min(notas) if notas else None


def achar(rom, nomes):
    rom, regioes = separar(rom)
    melhor = None
    for c in nomes:
        n = nota_melhor(rom, c, regioes)
        if n is not None and (melhor is None or n < melhor[0]):
            melhor = (n, c)
    return melhor[1] if melhor else None


# -- nome No-Intro pelo CRC32 do arquivo (o mesmo nome das imagens e cheats)
DAT = 'metadat/no-intro/Sega - Mega Drive - Genesis.dat'
_banco = None


def banco_crc():
    global _banco
    if _banco is None:
        arq = os.path.join(CACHE, 'no-intro.dat')
        if not os.path.exists(arq):
            os.makedirs(CACHE, exist_ok=True)
            url = 'https://raw.githubusercontent.com/libretro/libretro-database/master/' + urllib.parse.quote(DAT)
            open(arq, 'wb').write(urllib.request.urlopen(url, timeout=120).read())
        texto = open(arq, encoding='utf-8', errors='replace').read()
        _banco = {}
        for nome, corpo in re.findall(r'game \(\s*name "([^"]*)"(.*?)\n\)', texto, re.S):
            for crc in re.findall(r'crc ([0-9A-Fa-f]{8})', corpo):
                _banco[crc.upper()] = nome
    return _banco


def nome_no_intro(caminho):
    """nome do jogo pelo CRC (com cache por tamanho e data); None se nao conhecido"""
    arq = os.path.join(CACHE, 'crcs.json')
    try:
        crcs = json.load(open(arq, encoding='utf-8'))
    except (OSError, ValueError):
        crcs = {}
    st = os.stat(caminho)
    chave = '%s|%d|%d' % (os.path.abspath(caminho), st.st_size, int(st.st_mtime))
    if chave not in crcs:
        crcs[chave] = '%08X' % (zlib.crc32(open(caminho, 'rb').read()) & 0xFFFFFFFF)
        os.makedirs(CACHE, exist_ok=True)
        json.dump(crcs, open(arq, 'w', encoding='utf-8'))
    return banco_crc().get(crcs[chave])


def nome_arquivo_libretro(nome):
    """o libretro troca os caracteres proibidos em nomes de arquivo por _"""
    return re.sub(r'[&*/:`<>?\|]', '_', nome)


def achar_rom(caminho, nomes):
    """melhor nome da lista para o arquivo da ROM: pelo CRC, senao pelo nome"""
    exato = nome_no_intro(caminho)
    if exato:
        exato = nome_arquivo_libretro(exato)
        if exato in nomes:
            return exato
        achado = achar(exato, nomes)
        if achado:
            return achado
    return achar(os.path.splitext(os.path.basename(caminho))[0], nomes)


def baixar(caminho_repo):
    """baixa com cache; alguns arquivos do repositorio sao atalhos (o
    conteudo e o nome de outra imagem na mesma pasta)"""
    local = os.path.join(CACHE, caminho_repo.replace('/', os.sep))
    if not os.path.exists(local) or open(local, 'rb').read(4) != PNG:
        os.makedirs(os.path.dirname(local), exist_ok=True)
        url = 'https://raw.githubusercontent.com/%s/master/%s' % (REPO, urllib.parse.quote(caminho_repo))
        dados = urllib.request.urlopen(url, timeout=60).read()
        if not dados.startswith(PNG) and len(dados) < 300:
            alvo = os.path.dirname(caminho_repo) + '/' + os.path.basename(dados.decode('utf-8').strip())
            return baixar(alvo)
        open(local, 'wb').write(dados)
    return local


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    tipo = 'capa'
    if '--tipo' in sys.argv:
        tipo = sys.argv[sys.argv.index('--tipo') + 1]
        args.remove(tipo)
    raiz, pastas = args[0], args[1:]
    todos = lista_libretro()
    pasta_tipo = PASTA_TIPO[tipo] + '/'
    nomes = [p[len(pasta_tipo):-4] for p in todos if p.startswith(pasta_tipo)]
    for pasta in pastas:
        origem = os.path.join(raiz, 'TECTOY', 'ROM', pasta)
        destino = os.path.join(raiz, 'TECTOY', 'CAPAS', pasta)
        os.makedirs(destino, exist_ok=True)
        for arq in sorted(os.listdir(origem)):
            nome, ext = os.path.splitext(arq)
            if ext.lower() not in EXTENSOES:
                continue
            jogo = achar_rom(os.path.join(origem, arq), nomes)
            if not jogo:
                print('%-6s %-32s sem imagem no libretro' % (pasta, nome))
                continue
            dados = cap.gerar(baixar(pasta_tipo + jogo + '.png'), tipo)
            open(os.path.join(destino, nome + '.CAP'), 'wb').write(dados)
            print('%-6s %-32s %s' % (pasta, nome, jogo))


if __name__ == '__main__':
    main()
