"""cartao.py - o cartao do Mega Drive visto do PC (o configurador usa).

Pastas e jogos de /TECTOY/ROM, imagem de cada jogo (.CAP), cheats (.CHT),
patch de save (.PAT), regiao e escolhas do usuario em /TECTOY/CAPAS/fita.json.
"""
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import urllib.error
import urllib.request
import zipfile

AQUI = os.path.dirname(os.path.abspath(__file__))
# no executavel (PyInstaller) os arquivos de dados ficam em sys._MEIPASS
DADOS = getattr(sys, '_MEIPASS', os.path.join(AQUI, '..'))
sys.path.insert(0, AQUI)
import cap  # noqa: E402
import capas_cartao as capas  # noqa: E402
import cheats_cartao as cheats  # noqa: E402
import compatibilidade as compat  # noqa: E402
import patches_cartao as saves  # noqa: E402
import rksaves  # noqa: E402
import eeprom  # noqa: E402

EXTENSOES = capas.EXTENSOES
TIPOS_IMAGEM = [('padrao', 'Padrão do cartão'), ('capa', 'Capa'), ('titulo', 'Tela de título'),
                ('tela', 'Tela do jogo'), ('propria', 'Imagem do PC'), ('nenhuma', 'Sem imagem')]
NOME_IMAGEM = dict(TIPOS_IMAGEM)
PADROES = [('capa', 'Capa'), ('titulo', 'Tela de título'), ('tela', 'Tela do jogo')]
ROMANOS = re.compile(r'^[IVX]+$')
PROIBIDOS = re.compile(r'[\\/:*?"<>|]')


def achar_cartao():
    """a primeira unidade com TECTOY/ROM: letras no Windows, /Volumes no Mac,
    /media e /run/media no Linux"""
    if os.name == 'nt':
        lugares = ['%s:/' % letra for letra in 'DEFGHIJKLMNOPQRSTUVWXYZ']
    else:
        usuario = os.environ.get('USER', '')
        lugares = []
        for base in ('/Volumes', '/media/' + usuario, '/run/media/' + usuario, '/media', '/mnt'):
            if os.path.isdir(base):
                lugares += [os.path.join(base, d) for d in sorted(os.listdir(base))]
    for lugar in lugares:
        if os.path.isdir(os.path.join(lugar, 'TECTOY', 'ROM')):
            return lugar
    return ''


def formato_do_cartao(raiz):
    """'FAT32', 'FAT' (FAT16), 'exFAT'... de uma unidade removivel no Windows.
    None em disco fixo, fora do Windows ou se nao der para saber."""
    if os.name != 'nt':
        return None
    import ctypes
    unidade = os.path.splitdrive(os.path.abspath(raiz))[0]
    if not unidade or ctypes.windll.kernel32.GetDriveTypeW(unidade + '\\') != 2:     # DRIVE_REMOVABLE
        return None
    nome = ctypes.create_unicode_buffer(32)
    if not ctypes.windll.kernel32.GetVolumeInformationW(unidade + '\\', None, 0, None, None, None, nome, 32):
        return None
    return nome.value


def preparar_cartao(raiz, pasta='JOGOS'):
    """as pastas que o GhuLoader usa, num cartao recem-formatado"""
    os.makedirs(os.path.join(raiz, 'TECTOY', 'ROM', pasta), exist_ok=True)
    os.makedirs(os.path.join(raiz, 'TECTOY', 'SYS'), exist_ok=True)


def nome_no_menu(arquivo):
    """o mesmo nome_bonito do lancador: sem extensao, sem marcas () [] e
    sem espacos repetidos; nome todo em maiusculas vira Inicial Maiuscula"""
    base = re.sub(r'[\(\[][^\)\]]*[\)\]]', ' ', os.path.splitext(arquivo)[0].replace('_', ' '))
    palavras = base.split() or [os.path.splitext(arquivo)[0]]
    if any(c.islower() for c in base):
        return ' '.join(palavras)
    return ' '.join(p if ROMANOS.match(p) else p[:1] + p[1:].lower() for p in palavras)


_cabecalhos = {}


def cabecalho(caminho):
    """os 512 bytes do cabecalho (desintercala .smd), guardados enquanto o
    arquivo nao muda"""
    st = os.stat(caminho)
    marca = (st.st_size, st.st_mtime_ns)
    guardado = _cabecalhos.get(caminho)
    if guardado and guardado[0] == marca:
        return guardado[1]
    smd = st.st_size % 0x4000 == 0x200
    with open(caminho, 'rb') as f:
        d = f.read(0x4200 if smd else 0x200)
    if smd and len(d) >= 0x4200:
        bloco = d[0x200:0x4200]
        d = bytes(b for par in zip(bloco[0x2000:], bloco[:0x2000]) for b in par)
    d = d[:0x200].ljust(0x200, b'\0')
    _cabecalhos[caminho] = (marca, d)
    return d


def _texto(c, ini, fim):
    return re.sub(r'\s+', ' ', c[ini:fim].decode('latin-1', 'replace')).strip()


def ano(c):
    a = _texto(c, 0x118, 0x11C)
    return a if a[:1] in '12' and a.isdigit() else ''


def info_cartucho(caminho):
    c = cabecalho(caminho)
    i = [('Nome no cartucho', _texto(c, 0x150, 0x180) or _texto(c, 0x120, 0x150)),
         ('Código', _texto(c, 0x180, 0x18E)),
         ('Empresa e data', _texto(c, 0x110, 0x120)),
         ('Regiões', _texto(c, 0x1F0, 0x1F3)),
         ('Tamanho', '%d KB' % (os.path.getsize(caminho) // 1024))]
    return i


# -- bandeiras: os desenhos sao os do lancador (lancador/bandeiras.c)
BANDEIRAS = ['Brasil', 'EUA', 'Europa', 'Japão', 'Coreia', 'China', 'Mundo', 'Espanha',
             'França', 'Alemanha', 'Itália', 'Suécia', 'Holanda', 'Reino Unido']
CORES_BANDEIRA = {'W': (255, 255, 255), 'R': (219, 36, 0), 'B': (36, 73, 219), 'D': (0, 36, 146),
                  'G': (0, 182, 36), 'Y': (255, 219, 0), 'K': (0, 0, 0)}
# nome que vai no arquivo quando o usuario escolhe a bandeira (como no No-Intro)
MARCA_DA_BANDEIRA = ['Brazil', 'USA', 'Europe', 'Japan', 'Korea', 'China', 'World', 'Spain',
                     'France', 'Germany', 'Italy', 'Sweden', 'Netherlands', 'UK']
MARCAS = {'brazil': 0, 'brasil': 0, 'b': 0, 'br': 0, 'usa': 1, 'u': 1, 'us': 1, 'europe': 2,
          'e': 2, 'eu': 2, 'japan': 3, 'j': 3, 'jp': 3, 'korea': 4, 'k': 4, 'kr': 4, 'china': 5,
          'ch': 5, 'world': 6, 'w': 6, 'spain': 7, 's': 7, 'france': 8, 'f': 8, 'germany': 9,
          'g': 9, 'italy': 10, 'i': 10, 'sweden': 11, 'sw': 11, 'netherlands': 12, 'h': 12,
          'uk': 13, 'jue': 'jue', 'ue': 'ue', 'ju': 'ju'}
_desenhos = None


def desenhos_bandeiras():
    global _desenhos
    if _desenhos is None:
        fonte = open(os.path.join(DADOS, 'lancador', 'bandeiras.c'), encoding='utf-8').read()
        bloco = fonte[fonte.index('desenhos[N_BANDEIRAS]'):]
        bloco = bloco[:bloco.index('};')]
        linhas = re.findall(r'"([A-Z]{11})"', bloco)
        _desenhos = [''.join(linhas[i:i + 7]) for i in range(0, len(linhas), 7)]
    return _desenhos


_fm_por_jogo = None


def fm_do_jogo(c):
    """o $B01054 que o lancador usa no automatico: a lista de jogos com voz
    do lancador/opcoes.c (codigo do cartucho em $180) ou o padrao"""
    global _fm_por_jogo
    if _fm_por_jogo is None:
        fonte = open(os.path.join(DADOS, 'lancador', 'opcoes.c'), encoding='utf-8').read()
        _fm_por_jogo = [(k.encode('latin-1'), int(v, 16))
                        for k, v in re.findall(r'\{"([^"]+)",\s*0x([0-9A-Fa-f]{4})\}', fonte)]
    for k, v in _fm_por_jogo:
        if c[0x180:0x180 + len(k)] == k:
            return v
    return rksaves.FM_FIEL


def bandeiras(arquivo, c):
    """indices em BANDEIRAS, pelas marcas do nome ou pelo $1F0 (como o lancador)"""
    lista = []

    def junta(b):
        if b not in lista and len(lista) < 3:
            lista.append(b)
    for grupo in re.findall(r'[\(\[]([^\)\]]*)[\)\]]', arquivo):
        for parte in grupo.split(','):
            b = MARCAS.get(parte.strip().lower())
            if b == 'jue':
                junta(6)
            elif b == 'ue':
                junta(1), junta(2)
            elif b == 'ju':
                junta(3), junta(1)
            elif b is not None:
                junta(b)
    if lista:
        return [6] if sorted(lista) == [1, 2, 3] else lista
    bits = 0
    for r in c[0x1F0:0x1F3].decode('latin-1'):
        bits |= {'J': 1, 'U': 4, 'E': 8}.get(r, int(r, 16) if r in '0123456789ABCDEF' else 0)
    if bits & 13 == 13:
        return [6]
    return [b for bit, b in ((1, 3), (4, 1), (8, 2)) if bits & bit]


# -- cheats
TIPO_CODIGO = ['ROM', 'ROM', 'RAM', 'RAM']


def codigo_em_texto(tipo, end, valor):
    """o codigo ja decodificado, como endereco:valor"""
    return '%06X:%0*X' % (end, 2 if tipo in (1, 3) else 4, valor)


def ler_cheats(caminho):
    """[{'desc', 'codigos': [(tipo, end, valor)], 'ar', 'ligado'}] do .CHT"""
    try:
        d = open(caminho, 'rb').read()
    except OSError:
        return []
    if d[:4] != b'FCHT':
        return []
    n, p, lista = struct.unpack('>H', d[6:8])[0], 24, []
    for i in range(n):
        nc, td = d[p] & 0x7F, d[p + 1]
        desc = d[p + 2:p + 2 + td].decode('utf-8', 'replace')
        q = p + 2 + td + (td & 1)
        codigos = []
        for k in range(nc):
            v, valor = struct.unpack('>IH', d[q + 6 * k:q + 6 * k + 6])
            codigos.append((v >> 24, v & 0xFFFFFF, valor))
        lista.append({'desc': desc, 'codigos': codigos, 'ar': bool(d[p] & 0x80),
                      'ligado': bool(d[8 + (i >> 3)] & (0x80 >> (i & 7)))})
        p = q + 6 * nc
    return lista


def gravar_cheats(caminho, lista):
    """grava a lista; devolve quantos couberam (limite de 4 KB e 128)"""
    ligados = {c['desc'] for c in lista if c['ligado']}
    dados = cheats.gerar([(c['desc'], c['codigos'], c['ar']) for c in lista], ligados)
    os.makedirs(os.path.dirname(caminho), exist_ok=True)
    open(caminho, 'wb').write(dados)
    return struct.unpack('>H', dados[6:8])[0]


def decodificar_texto(texto):
    """'ABLT-CA9Y + FFFE12:0009' -> (codigos, eh_action_replay, partes que nao deu)"""
    codigos, ruins, gg = [], [], False
    for parte in re.split(r'[+\s,;]+', texto.strip()):
        if not parte:
            continue
        c = cheats.decodificar(parte)
        if not c:
            ruins.append(parte)
        codigos += c
        gg = gg or cheats.eh_game_genie(parte)
    return codigos, not gg, ruins


# -- o boot loader (MDI.BIN) vem do release mais novo no GitHub
REPOSITORIO = 'ghurone/GhuLoader'
CLIENTE = {'User-Agent': 'GhuLoader-configurador', 'Accept': 'application/vnd.github+json'}
MDI_TAM = 0x1F000


def eh_ghuloader(dados):
    return len(dados) >= 0x200 and dados[0x100:0x110] == b'SEGA MEGA DRIVE ' and \
        dados[0x120:0x129] == b'GHULOADER'


def ultimo_boot_loader():
    """(versao, bytes do MDI.BIN) do release mais novo"""
    url = 'https://api.github.com/repos/%s/releases/latest' % REPOSITORIO
    try:
        info = json.load(urllib.request.urlopen(urllib.request.Request(url, headers=CLIENTE), timeout=20))
    except urllib.error.HTTPError as e:
        if e.code == 404:
            raise ValueError('ainda não há release do GhuLoader em github.com/%s' % REPOSITORIO)
        raise
    except urllib.error.URLError:
        raise ValueError('sem conexão com o GitHub')
    arq = [a for a in info.get('assets', []) if a['name'].upper() == 'MDI.BIN']
    if not arq:
        raise ValueError('o release %s não tem o MDI.BIN' % info.get('tag_name', ''))
    pedido = urllib.request.Request(arq[0]['browser_download_url'], headers={'User-Agent': CLIENTE['User-Agent']})
    dados = urllib.request.urlopen(pedido, timeout=60).read()
    if len(dados) != MDI_TAM or not eh_ghuloader(dados):
        raise ValueError('o MDI.BIN do release %s não é o GhuLoader' % info['tag_name'])
    return info['tag_name'], dados


SAVES = os.path.join('TECTOY', 'SAVE', 'RKSAVES.BIN')
CHAVES = os.path.join('TECTOY', 'CAPAS', 'chaves.json')      # chave do save de cada ROM


class Cartao:
    def __init__(self, raiz):
        self.raiz = raiz
        self.arq_config = os.path.join(raiz, 'TECTOY', 'CAPAS', 'fita.json')
        try:
            self.config = json.load(open(self.arq_config, encoding='utf-8'))
        except (OSError, ValueError):
            self.config = {}
        self.config.setdefault('padrao', 'capa')
        self.config.setdefault('jogos', {})

    def arquivos_de_atualizacao(self):
        """BOOT0*/BOOT1* em TECTOY/SYS: o boot do console grava esses arquivos
        na flash ao ligar (atualizador da Tectoy)"""
        sys_ = os.path.join(self.raiz, 'TECTOY', 'SYS')
        try:
            nomes = os.listdir(sys_)
        except OSError:
            return []
        return [n for n in nomes if n.upper().startswith(('BOOT0', 'BOOT1'))]

    def menus_no_sys(self):
        """arquivos MDI* em TECTOY/SYS: o firmware carrega um deles"""
        sys_ = os.path.join(self.raiz, 'TECTOY', 'SYS')
        try:
            return [n for n in os.listdir(sys_) if n.upper().startswith('MDI')]
        except OSError:
            return []

    def boot_loader(self):
        """('ghuloader' | 'outro' | 'nenhum', bytes do MDI que esta no cartao)"""
        menus = self.menus_no_sys()
        if not menus:
            return 'nenhum', b''
        dados = open(os.path.join(self.raiz, 'TECTOY', 'SYS', menus[0]), 'rb').read()
        return ('ghuloader' if eh_ghuloader(dados) else 'outro'), dados

    def instalar_boot_loader(self, dados, versao):
        """Grava o MDI.BIN. Um menu que nao e o GhuLoader (o da Tectoy, o do
        Neto) vai para TECTOY/ORIGINAL: dentro da SYS o firmware poderia
        carregar a copia no lugar do novo."""
        sys_ = os.path.join(self.raiz, 'TECTOY', 'SYS')
        guarda = os.path.join(self.raiz, 'TECTOY', 'ORIGINAL')
        os.makedirs(sys_, exist_ok=True)
        for nome in self.menus_no_sys():
            p = os.path.join(sys_, nome)
            if eh_ghuloader(open(p, 'rb').read()):
                os.remove(p)
                continue
            os.makedirs(guarda, exist_ok=True)
            destino = os.path.join(guarda, nome)
            if os.path.exists(destino):
                destino = os.path.join(guarda, hashlib.md5(open(p, 'rb').read()).hexdigest()[:8] + '_' + nome)
            shutil.move(p, destino)
        with open(os.path.join(sys_, 'MDI.BIN'), 'wb') as f:
            f.write(dados)
        self.config['boot_loader'] = versao
        self.salvar_config()

    def criar_saves(self):
        """O lancador nao cria arquivos no cartao, so reescreve setores: o
        arquivo de saves nasce aqui, zerado. True se foi criado agora."""
        p = os.path.join(self.raiz, SAVES)
        if os.path.exists(p):
            return False
        rksaves.criar(p)
        return True

    # saves
    def saves(self):
        return rksaves.Saves(os.path.join(self.raiz, SAVES))

    def save_do_jogo(self, pasta, arq):
        """a entrada do jogo no RKSAVES.BIN, ou None"""
        return self.saves().achar(cabecalho(self.rom(pasta, arq)))

    def exportar_save(self, pasta, arq, destino):
        """grava o save do jogo como o jogo ve a SRAM (o .srm dos emuladores)"""
        cab = cabecalho(self.rom(pasta, arq))
        s = self.saves()
        e = s.achar(cab)
        if not e or not e.tam:
            raise ValueError('este jogo ainda não tem save no cartão')
        open(destino, 'wb').write(rksaves.para_emulador(cab, s.ler(e)))

    def exportar_entrada(self, e, destino):
        """save de um jogo que talvez nem esteja no cartao: sem a ROM, so os bytes guardados"""
        achado = self.indice_roms().get(e.chave)
        dados = self.saves().ler(e)
        if achado:
            dados = rksaves.para_emulador(cabecalho(self.rom(*achado[0])), dados)
        open(destino, 'wb').write(dados)

    def importar_save(self, pasta, arq, origem):
        cab = cabecalho(self.rom(pasta, arq))
        self.saves().gravar(cab, rksaves.do_emulador(cab, open(origem, 'rb').read()))

    def apagar_save(self, e):
        self.saves().apagar(e)

    def opcoes(self, pasta, arq):
        e = self.save_do_jogo(pasta, arq)
        return e.opcoes if e else 0

    def gravar_opcoes(self, pasta, arq, opcoes):
        self.saves().gravar_opcoes(cabecalho(self.rom(pasta, arq)), opcoes)

    def aumentar_saves(self):
        self.saves().aumentar(1)

    def indice_roms(self, progresso=None):
        """chave do save -> [(pasta, arquivo)] de todas as ROMs do cartao. Ler
        o cabecalho de cada ROM demora (quase um minuto num cartao cheio):
        as chaves ficam em CHAVES, no cartao, enquanto o arquivo nao muda."""
        base = os.path.join(self.raiz, 'TECTOY', 'ROM')
        arq_chaves = os.path.join(self.raiz, CHAVES)
        try:
            guardado = json.load(open(arq_chaves, encoding='utf-8'))
        except (OSError, ValueError):
            guardado = {}
        roms = [(os.path.relpath(d, base).replace(os.sep, '/'), a)
                for d, _, arqs in os.walk(base) for a in arqs if a.lower().endswith(EXTENSOES)]
        novo, indice, lidos = {}, {}, 0
        for n, (pasta, a) in enumerate(roms):
            rel = pasta + '/' + a
            try:
                st = os.stat(self.rom(pasta, a))
            except OSError:
                continue
            marca = [st.st_size, int(st.st_mtime)]
            k = guardado.get(rel)
            if not k or k[:2] != marca:
                k = marca + [rksaves.chave(cabecalho(self.rom(pasta, a))).hex()]
                lidos += 1
                if progresso and lidos % 25 == 0:
                    progresso(n, len(roms))
            novo[rel] = k
            indice.setdefault(bytes.fromhex(k[2]), []).append((pasta, a))
        if lidos or len(novo) != len(guardado):
            json.dump(novo, open(arq_chaves, 'w', encoding='utf-8'))
        return indice

    def salvar_config(self):
        os.makedirs(os.path.dirname(self.arq_config), exist_ok=True)
        json.dump(self.config, open(self.arq_config, 'w', encoding='utf-8'), indent=1,
                  ensure_ascii=False)

    # caminhos
    def pastas(self):
        base = os.path.join(self.raiz, 'TECTOY', 'ROM')
        return sorted((p for p in os.listdir(base) if os.path.isdir(os.path.join(base, p))),
                      key=str.lower)

    def jogos(self, pasta):
        base = os.path.join(self.raiz, 'TECTOY', 'ROM', pasta)
        return sorted((a for a in os.listdir(base) if a.lower().endswith(EXTENSOES)), key=str.lower)

    def rom(self, pasta, arq):
        return os.path.join(self.raiz, 'TECTOY', 'ROM', pasta, arq)

    def extra(self, pasta, arq, raiz, ext):
        return os.path.join(self.raiz, 'TECTOY', raiz, pasta, os.path.splitext(arq)[0] + ext)

    def cap(self, pasta, arq):
        return self.extra(pasta, arq, 'CAPAS', '.CAP')

    def cht(self, pasta, arq):
        return self.extra(pasta, arq, 'CHEATS', '.CHT')

    def pat(self, pasta, arq):
        return self.extra(pasta, arq, 'PATCH', '.PAT')

    # escolhas guardadas
    def _jogo(self, pasta, arq, criar=False):
        chave = pasta + '/' + arq
        j = self.config['jogos'].get(chave)
        if j is not None and 'tipo' in j:            # formato antigo: so a imagem
            j = self.config['jogos'][chave] = {'imagem': j}
        if j is None and criar:
            j = self.config['jogos'][chave] = {}
        return j if j is not None else {}

    def imagem(self, pasta, arq):
        return self._jogo(pasta, arq).get('imagem', {'tipo': 'padrao'})

    def escolher_imagem(self, pasta, arq, valor):
        self._jogo(pasta, arq, criar=True)['imagem'] = valor
        self.salvar_config()

    def tipo_imagem(self, pasta, arq):
        t = self.imagem(pasta, arq)['tipo']
        return self.config['padrao'] if t == 'padrao' else t

    def cheats_proprios(self, pasta, arq):
        return self._jogo(pasta, arq).get('cheats', [])

    def guardar_cheats_proprios(self, pasta, arq, lista):
        self._jogo(pasta, arq, criar=True)['cheats'] = lista
        self.salvar_config()

    # resumo para a lista
    def resumo(self, pasta, arq):
        tipo = self.imagem(pasta, arq)['tipo']
        if tipo == 'nenhuma':
            img = 'Sem imagem'
        else:
            img = NOME_IMAGEM[self.tipo_imagem(pasta, arq)]
            if not os.path.exists(self.cap(pasta, arq)):
                img = 'Falta'
        lista = ler_cheats(self.cht(pasta, arq))
        on = sum(c['ligado'] for c in lista)
        ch = ('%d de %d' % (on, len(lista)) if on else str(len(lista))) if lista else ''
        patch = 'Sim' if os.path.exists(self.pat(pasta, arq)) else ''
        return img, ch, self.situacao_save(pasta, arq)[0], patch, self.compatibilidade(pasta, arq)

    def compatibilidade(self, pasta, arq):
        """(nivel, texto) do compatibilidade.py, ou None se nao ha nada a dizer"""
        rom = self.rom(pasta, arq)
        tam = os.path.getsize(rom)
        if tam % 0x4000 == 0x200:           # .smd: o cabecalho de 512 bytes nao e do jogo
            tam -= 0x200
        return compat.avaliar(rom, cabecalho(rom), tam, lambda: saves.analise.carregar(rom))

    def situacao_save(self, pasta, arq):
        """('Sim', 'EEPROM' ou '' se nao salva, explicacao) sem analisar a ROM
        inteira. Jogo sem save tambem pode ter .PAT, so com as correcoes de DMA"""
        c = cabecalho(self.rom(pasta, arq))
        tem_patch = os.path.exists(self.pat(pasta, arq))
        ee = eeprom.detectar(c)
        if ee and not ee.suportado:
            return 'EEPROM', ('Salva num chip EEPROM de placa %s, que o GhuLoader ainda não imita: '
                              'o jogo roda, mas não salva.' % ee.nome_placa)
        if ee:
            if tem_patch:
                return 'EEPROM', 'Salva no cartão: o console imita o chip EEPROM do cartucho.'
            return 'EEPROM', 'Salva num chip EEPROM. Gere o patch para o console imitar o chip.'
        if c[0x1B0:0x1B2] != b'RA':
            return '', 'Este jogo não salva progresso.'
        ini, fim = struct.unpack('>II', c[0x1B4:0x1BC])
        if fim - ini < 16:
            return 'EEPROM', 'Salva num chip EEPROM, que o GhuLoader ainda não sabe imitar.'
        if tem_patch:
            return 'Sim', 'Salva no cartão com o patch de save.'
        return 'Sim', 'Ainda sem patch. Gere o patch para saber se o jogo precisa de um.'

    # jogos
    def adicionar(self, pasta, origem):
        """copia uma ROM (ou a primeira ROM de um .zip) para a pasta; devolve o nome"""
        destino_pasta = os.path.join(self.raiz, 'TECTOY', 'ROM', pasta)
        if origem.lower().endswith('.zip'):
            with zipfile.ZipFile(origem) as z:
                nomes = [n for n in z.namelist() if n.lower().endswith(EXTENSOES)]
                if not nomes:
                    raise ValueError('o .zip não tem ROM de Mega Drive')
                nome = os.path.basename(nomes[0])
                destino = self._livre(destino_pasta, nome)
                with z.open(nomes[0]) as f, open(destino, 'wb') as g:
                    shutil.copyfileobj(f, g)
        else:
            destino = self._livre(destino_pasta, os.path.basename(origem))
            shutil.copyfile(origem, destino)
        return os.path.basename(destino)

    @staticmethod
    def _livre(pasta, nome):
        base, ext = os.path.splitext(nome)
        destino, n = os.path.join(pasta, nome), 2
        while os.path.exists(destino):
            destino = os.path.join(pasta, '%s (%d)%s' % (base, n, ext))
            n += 1
        return destino

    def remover(self, pasta, arq):
        """apaga a ROM, a imagem, os cheats e o patch (o save fica no RKSAVES.BIN)"""
        for f in (self.rom(pasta, arq), self.cap(pasta, arq), self.cht(pasta, arq), self.pat(pasta, arq)):
            if os.path.exists(f):
                os.remove(f)
        self.config['jogos'].pop(pasta + '/' + arq, None)
        self.salvar_config()

    def nova_pasta(self, nome):
        os.makedirs(os.path.join(self.raiz, 'TECTOY', 'ROM', nome))

    def definir_bandeiras(self, pasta, arq, lista):
        """troca as marcas de regiao do nome do arquivo (o lancador le a bandeira
        de la e nao mostra as marcas). Lista vazia: volta a usar o cartucho."""
        base = os.path.splitext(arq)[0]

        def so_regiao(m):
            partes = [p.strip().lower() for p in m.group(1).split(',')]
            return '' if all(p in MARCAS for p in partes) else m.group(0)
        base = re.sub(r'\s*\(([^)]*)\)', so_regiao, base).strip()
        if lista:
            base += ' (%s)' % ', '.join(MARCA_DA_BANDEIRA[b] for b in lista)
        return arq if base == os.path.splitext(arq)[0] else self.renomear(pasta, arq, base)

    def renomear(self, pasta, arq, novo):
        """renomeia a ROM, a imagem, os cheats e o patch; o save vem do cabecalho"""
        novo_arq = novo + os.path.splitext(arq)[1]
        for antigo, f in ((self.rom(pasta, arq), self.rom(pasta, novo_arq)),
                          (self.cap(pasta, arq), self.cap(pasta, novo_arq)),
                          (self.cht(pasta, arq), self.cht(pasta, novo_arq)),
                          (self.pat(pasta, arq), self.pat(pasta, novo_arq))):
            if os.path.exists(antigo):
                os.rename(antigo, f)
        chave = pasta + '/' + arq
        if chave in self.config['jogos']:
            self.config['jogos'][pasta + '/' + novo_arq] = self.config['jogos'].pop(chave)
            self.salvar_config()
        return novo_arq

    # geracao (demora: rodar fora da janela)
    def imagem_original(self, pasta, arq, escolha=None):
        """(caminho local da imagem, formato do .CAP) ou (None, None)"""
        escolha = escolha or self.imagem(pasta, arq)
        tipo = escolha['tipo']
        if tipo == 'padrao':
            tipo = self.config['padrao']
        if tipo == 'nenhuma':
            return None, None
        if tipo == 'propria':
            return escolha.get('arquivo'), escolha.get('formato', 'capa')
        nome, _ = self.nome_libretro(pasta, arq, tipo)
        if not nome:
            return None, tipo
        return self.imagem_libretro(tipo, nome), tipo

    # o jogo no acervo do libretro: achado sozinho ou escolhido
    def nomes_libretro(self, tipo):
        return capas.nomes(tipo)

    def nome_libretro(self, pasta, arq, tipo):
        """(nome no libretro, True se foi escolhido a mao)"""
        nomes = self.nomes_libretro(tipo)
        escolhido = self._jogo(pasta, arq).get('libretro')
        if escolhido in nomes:
            return escolhido, True
        return capas.achar_rom(self.rom(pasta, arq), nomes), False

    def escolher_libretro(self, pasta, arq, nome):
        """nome None: volta a achar sozinho"""
        j = self._jogo(pasta, arq, criar=True)
        if nome:
            j['libretro'] = nome
        else:
            j.pop('libretro', None)
        self.salvar_config()

    def imagem_libretro(self, tipo, nome):
        return capas.baixar(capas.PASTA_TIPO[tipo] + '/' + nome + '.png')

    def gerar_imagem(self, pasta, arq):
        orig, formato = self.imagem_original(pasta, arq)
        destino = self.cap(pasta, arq)
        if not orig:
            if self.imagem(pasta, arq)['tipo'] == 'nenhuma' and os.path.exists(destino):
                os.remove(destino)
            return False
        os.makedirs(os.path.dirname(destino), exist_ok=True)
        open(destino, 'wb').write(cap.gerar(orig, formato))
        return True

    def gerar_cheats(self, pasta, arq):
        """lista do libretro mais os cheats proprios; mantem o que estava ligado"""
        antigos = {c['desc'] for c in ler_cheats(self.cht(pasta, arq)) if c['ligado']}
        _, lista = cheats.cheats_do_jogo(self.rom(pasta, arq), cheats.lista_db())
        novos = [{'desc': d, 'codigos': cods, 'ar': ar, 'ligado': d in antigos} for d, cods, ar in lista]
        for p in self.cheats_proprios(pasta, arq):
            cods, ar, _ = decodificar_texto(p['codigo'])
            novos.insert(0, {'desc': p['desc'], 'codigos': cods, 'ar': ar, 'ligado': p['desc'] in antigos})
        if not novos:
            return 0
        return gravar_cheats(self.cht(pasta, arq), novos)

    def gerar_patch(self, pasta, arq):
        """(tipo, escritas); grava ou apaga o .PAT"""
        rom = saves.analise.carregar(self.rom(pasta, arq))
        tipo, escritas, words, trocas, fim, ee = saves.situacao(rom)
        dma = saves.disparos_dma(rom)
        destino = self.pat(pasta, arq)
        ee = ee if ee and ee.suportado else None
        if escritas or words or trocas or dma:
            os.makedirs(os.path.dirname(destino), exist_ok=True)
            open(destino, 'wb').write(saves.gerar(rom, escritas, trocas, fim, dma, words, ee)[0])
        elif os.path.exists(destino):
            os.remove(destino)
        return tipo, len(escritas) + len(trocas) + len(words), ee


# -- preparo: o configurador roda isto em varios processos ao mesmo tempo
def baixar_listas():
    """as listas do libretro, uma vez so, antes de abrir os processos"""
    capas.lista_libretro()
    cheats.lista_db()
    capas.banco_crc()


def motivo(e):
    if isinstance(e, (urllib.error.URLError, TimeoutError)) and not isinstance(e, urllib.error.HTTPError):
        return 'sem conexão com a internet'
    return str(e) or type(e).__name__


def preparar_jogo(raiz, pasta, item, copiar):
    """copia a ROM (se for o caso) e gera imagem, cheats e patch; um passo
    que falha nao impede os outros. -> (arquivo, resumo, erros)"""
    c = Cartao(raiz)
    try:
        arq = c.adicionar(pasta, item) if copiar else item
    except Exception as e:      # noqa: BLE001 (vai para o aviso)
        return None, None, [motivo(e)]
    erros = []
    for passo in (c.gerar_imagem, c.gerar_cheats, c.gerar_patch):
        try:
            passo(pasta, arq)
        except Exception as e:      # noqa: BLE001
            erros.append(motivo(e))
    return arq, c.resumo(pasta, arq), erros
