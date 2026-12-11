"""rksaves.py - o arquivo de saves do cartao, TECTOY/SAVE/RKSAVES.BIN (comum/save.h).

O arquivo e uma fila de blocos iguais, e o boot loader conta os blocos pelo
tamanho dele. Cada bloco tem 32 setores de diretorio (256 entradas de 64
bytes) e 256 slots de 32 KB, na ordem das entradas.

Entrada: "RKSV", a chave do jogo (codigo do cartucho de $180, checksum de
$18E e nome internacional de $150), o tamanho do save (0 = so as opcoes do
botao C), a soma das words do save e as opcoes.

O save fica no cartao como o cartucho guarda: numa SRAM so de bytes impares
(ou pares), so esses bytes. Emuladores como o Genesis Plus GX gravam a faixa
como o jogo ve, com o outro byte de cada word sobrando.
"""
import os
import struct

import eeprom

MAGICA = b'RKSV'
ENTRADA = 64
POR_BLOCO = 256
DIR = 32 * 512
SLOT = 32 * 1024
BLOCO = DIR + POR_BLOCO * SLOT
BLOCOS_NOVO = 4

OP_REGIAO, OP_RAPIDA, OP_SEM_SAVE = 0x03, 0x04, 0x08
REGIOES = ('', 'Japão', 'Américas', 'Europa')

# opcoes avancadas (lancador/opcoes.h): 0 = padrao. 68000 e Z80 guardam o
# byte alto do clock + 1 ($0n03 e $0n07); YM, o byte baixo do $B01054
OP_M68K, OP_Z80, OP_YM = 0xF0, 0xF00, 0x3F000
OP_AVANCADO = OP_RAPIDA | OP_M68K | OP_Z80 | OP_YM
PASSO_FIEL = 5
FM_FIEL = 0x261F
YM_MIN, YM_MAX = 0x14, 0x28


def passo_68k(op):
    n = (op >> 4) & 15
    return n - 1 if n else (0 if op & OP_RAPIDA else PASSO_FIEL)     # o "68000 rapido" de antes


Z80_ULTIMO = 10     # o passo 10 e o $0008 (94%), o mais lento que o Neto usa


def passo_z80(op):
    n = (op >> 8) & 15
    return n - 1 if n else PASSO_FIEL


def registrador_z80(p):
    return (p << 8 | 0x07) if p < Z80_ULTIMO else 0x0008


def divisor_z80(p):
    """o divisor do clock em decimos: byte baixo * 10 + byte alto"""
    return 70 + p if p < Z80_ULTIMO else 80


def timer_ym(op):
    """byte baixo do $B01054 escolhido; 0 = o do jogo"""
    return (op >> 12) & 0x3F


def com_clocks(op, m68k, z80, ym):
    op &= ~OP_AVANCADO
    if m68k != PASSO_FIEL:
        op |= (m68k + 1) << 4
    if z80 != PASSO_FIEL:
        op |= (z80 + 1) << 8
    return op | (ym << 12)


# as mesmas contas do lancador/opcoes.c (inteiras, para dar os mesmos numeros):
# porcentagem do original pela formula do registrador, com o valor fiel a 100%
def pct_68k(p):
    return (3500 + (30 + p) // 2) // (30 + p)


def pct_z80(p):
    return (7500 + divisor_z80(p) // 2) // divisor_z80(p)


def pct_ym(t):
    return (3100 + t // 2) // t


def mhz(centesimos):
    return '%d,%02d MHz' % divmod(centesimos, 100)


def mhz_68k(p):
    return mhz(26845 // (30 + p))       # 7,67 MHz (o original) x 35


def mhz_z80(p):
    return mhz(26850 // divisor_z80(p))       # 3,58 MHz x 75


def chave(cab):
    return cab[0x180:0x18E] + cab[0x18E:0x190] + cab[0x150:0x170]


def soma(dados):
    """a soma do comum/save.c: words big-endian somadas em 32 bits"""
    n = len(dados) // 2
    return sum(struct.unpack('>%dH' % n, dados[:2 * n])) & 0xFFFFFFFF


def sram(cab):
    """(inicio par, bytes da faixa, passo, fase) pelo cabecalho; None sem SRAM.
    passo 2: so os bytes impares (fase 1) ou pares (fase 0) existem"""
    if cab[0x1B0:0x1B2] != b'RA':
        return None
    ini = int.from_bytes(cab[0x1B4:0x1B8], 'big') & ~1
    fim = int.from_bytes(cab[0x1B8:0x1BC], 'big') | 1
    if fim < ini or ini < 0x200000 or fim >= 0x400000:
        return None
    tipo = (cab[0x1B2] >> 3) & 3
    return ini, fim - ini + 1, 2 if tipo >= 2 else 1, 1 if tipo == 3 else 0


def regiao_cartucho(cab):
    """a regiao do modo automatico, como no lancador/opcoes.c: com Americas
    na lista ($1F0), fica Americas"""
    bits = 0
    for r in cab[0x1F0:0x1F3].decode('latin-1'):
        if r in 'JUE':
            bits |= {'J': 1, 'U': 4, 'E': 8}[r]
        elif r in '0123456789ABCDF':
            bits |= int(r, 16)
    return 2 if bits & 4 else 3 if bits & 8 else 1 if bits & 1 else 2


def descrever_opcoes(op):
    partes = []
    if REGIOES[op & OP_REGIAO]:
        partes.append(REGIOES[op & OP_REGIAO])
    if passo_68k(op) != PASSO_FIEL:
        partes.append('68000 a %d%%' % pct_68k(passo_68k(op)))
    if passo_z80(op) != PASSO_FIEL:
        partes.append('Z80 a %d%%' % pct_z80(passo_z80(op)))
    if timer_ym(op):
        partes.append('YM %04X' % ((FM_FIEL & 0xFF00) | timer_ym(op)))
    if op & OP_SEM_SAVE:
        partes.append('sem save')
    return ', '.join(partes)


class Entrada:
    def __init__(self, slot, bruto):
        self.slot = slot
        self.chave = bruto[4:52]
        self.tam, self.soma, self.opcoes = struct.unpack('>III', bruto[52:64])

    @property
    def nome(self):
        """nome internacional do cabecalho, para quando a ROM nao esta no cartao"""
        return ' '.join(self.chave[16:48].decode('latin-1', 'replace').split()) or \
            self.chave[:14].decode('latin-1', 'replace').strip()


class Saves:
    def __init__(self, caminho):
        self.caminho = caminho

    def blocos(self):
        return os.path.getsize(self.caminho) // BLOCO

    def capacidade(self):
        return self.blocos() * POR_BLOCO

    @staticmethod
    def _pos_entrada(slot):
        return (slot // POR_BLOCO) * BLOCO + (slot % POR_BLOCO) * ENTRADA

    @staticmethod
    def _pos_dados(slot):
        return (slot // POR_BLOCO) * BLOCO + DIR + (slot % POR_BLOCO) * SLOT

    def entradas(self):
        """as entradas em uso; e a lista de slots livres"""
        usadas, livres = [], []
        with open(self.caminho, 'rb') as f:
            for b in range(self.blocos()):
                f.seek(b * BLOCO)
                d = f.read(DIR)
                for i in range(POR_BLOCO):
                    bruto = d[i * ENTRADA:(i + 1) * ENTRADA]
                    slot = b * POR_BLOCO + i
                    if bruto[:4] == MAGICA:
                        usadas.append(Entrada(slot, bruto))
                    else:
                        livres.append(slot)
        return usadas, livres

    def achar(self, cab):
        k = chave(cab)
        usadas, livres = self.entradas()
        for e in usadas:
            if e.chave == k:
                return e
        return None

    def ler(self, e):
        with open(self.caminho, 'rb') as f:
            f.seek(self._pos_dados(e.slot))
            return f.read(min(e.tam, SLOT))

    def _gravar_entrada(self, slot, k, tam, s, opcoes):
        with open(self.caminho, 'r+b') as f:
            f.seek(self._pos_entrada(slot))
            f.write(MAGICA + k + struct.pack('>III', tam, s, opcoes))

    def gravar(self, cab, dados):
        """poe o save do jogo no cartao (no slot dele ou num livre)"""
        if len(dados) > SLOT:
            raise ValueError('o save tem mais de 32 KB')
        e = self.achar(cab)
        if e:
            slot, opcoes = e.slot, e.opcoes
        else:
            livres = self.entradas()[1]
            if not livres:
                raise ValueError('o arquivo de saves está cheio')
            slot, opcoes = livres[0], 0
        with open(self.caminho, 'r+b') as f:
            f.seek(self._pos_dados(slot))
            f.write(dados)
        self._gravar_entrada(slot, chave(cab), len(dados), soma(dados), opcoes)

    def apagar(self, e):
        """tira o save e deixa as opcoes do jogo; sem save, as opcoes voltam ao padrao"""
        if e.opcoes and e.tam:
            self._gravar_entrada(e.slot, e.chave, 0, 0, e.opcoes)
            return
        with open(self.caminho, 'r+b') as f:
            f.seek(self._pos_entrada(e.slot))
            f.write(bytes(ENTRADA))

    def gravar_opcoes(self, cab, opcoes):
        """como o botao C do console. Sem save e com as opcoes no padrao, o
        lugar fica livre"""
        e = self.achar(cab)
        if e and e.opcoes == opcoes:
            return
        if e and not e.tam and not opcoes:
            self.apagar(e)
        elif e:
            self._gravar_entrada(e.slot, e.chave, e.tam, e.soma, opcoes)
        elif opcoes:
            livres = self.entradas()[1]
            if not livres:
                raise ValueError('o arquivo de saves está cheio')
            self._gravar_entrada(livres[0], chave(cab), 0, 0, opcoes)

    def aumentar(self, blocos=1):
        zeros = bytes(1 << 20)
        with open(self.caminho, 'ab') as f:
            resta = blocos * BLOCO
            while resta:
                n = min(resta, len(zeros))
                f.write(zeros[:n])
                resta -= n


def criar(caminho, blocos=BLOCOS_NOVO):
    os.makedirs(os.path.dirname(caminho), exist_ok=True)
    open(caminho, 'wb').close()
    Saves(caminho).aumentar(blocos)


# -- formatos de arquivo
def eeprom_imitado(cab):
    """o Eeprom que o boot loader imita neste jogo, ou None"""
    ee = eeprom.detectar(cab)
    return ee if ee and ee.suportado else None


def pode_importar(cab):
    return bool(eeprom_imitado(cab) or (sram(cab) and not eeprom.detectar(cab)))


def para_emulador(cab, dados):
    """o save do cartao como o jogo ve a faixa (o .srm do Genesis Plus GX).
    Num EEPROM, o .srm e a memoria do chip, byte a byte, como no cartao."""
    if eeprom.detectar(cab):
        return dados
    s = sram(cab)
    if not s:
        return dados
    ini, bruto, passo, fase = s
    if passo == 1 or len(dados) == bruto:      # save de antes (12/2026): ja e a faixa inteira
        return dados
    out = bytearray(b'\xFF' * (len(dados) * 2))
    out[fase::2] = dados
    return bytes(out)


def do_emulador(cab, arquivo):
    """save de emulador (faixa inteira, como o jogo ve) ou ja compacto -> o
    formato do cartao"""
    ee = eeprom.detectar(cab)
    if ee:
        if not ee.suportado:
            raise ValueError('o GhuLoader ainda não imita o EEPROM deste jogo')
        return arquivo[:ee.tamanho].ljust(ee.tamanho, b'\xFF')
    s = sram(cab)
    if not s:
        raise ValueError('este jogo não tem SRAM no cabeçalho')
    ini, bruto, passo, fase = s
    tam = bruto // passo
    if tam > SLOT:
        raise ValueError('a SRAM deste jogo tem mais de 32 KB')
    if passo == 2 and len(arquivo) > tam:
        arquivo = arquivo[fase::2]
    return arquivo[:tam].ljust(tam, b'\xFF')
