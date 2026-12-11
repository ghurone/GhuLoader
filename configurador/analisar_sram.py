"""analisar_sram.py - acha no codigo de um jogo as escritas de byte na SRAM.

O RedKid 2500 ignora escrita de byte na faixa da SRAM, entao cada uma tem
que virar um codigo $Axxx tratado por linha_a.s. Este e o prototipo no PC
do analisador que vai rodar no console na hora da carga.

Como procura:
  1. sementes: instrucoes com um endereco da SRAM como constante
     (lea $200001,a0 / move.l #$200000,d0 / move.b d0,$200001...)
  2. a partir de cada semente segue o codigo (desvios e chamadas, ate
     PROFUNDIDADE funcoes abaixo) e junta as escritas de byte em memoria
  3. escrita por registrador que talvez aponte para a RAM tambem entra:
     o linha_a.s confere o endereco e faz a escrita normal fora da SRAM
  4. escrita de word (move e clr) so na funcao da semente: ela funciona
     sem patch, e o patch so serve para o vigia saber na hora que o jogo
     salvou. Numa rotina de copia usada pelo jogo todo, custaria caro

Uso: python analisar_sram.py ROM [ROM...]       detalhes de cada jogo
     python analisar_sram.py --cartao E:/        resumo de todas as ROMs
"""
import os
import re
import sys
from collections import Counter

import capstone
from capstone import m68k_const as K

EXTENSOES = ('.bin', '.md', '.gen', '.smd')
PROFUNDIDADE = 3
MAX_INSTRUCOES = 3000

_md = capstone.Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_M68K_000)
_md.detail = True

REGISTRADOR = (K.M68K_AM_REG_DIRECT_DATA, K.M68K_AM_REG_DIRECT_ADDR)
FIM = ('rts', 'rte', 'rtr', 'jmp', 'bra', 'illegal')
DESVIO_ABS = (K.M68K_AM_ABSOLUTE_DATA_LONG, K.M68K_AM_ABSOLUTE_DATA_SHORT)


# -- ROM
def carregar(caminho):
    d = open(caminho, 'rb').read()
    # .smd de verdade: 512 bytes de cabecalho e blocos de 16 KB (muito .smd
    # por ai e ROM comum com outra extensao)
    if len(d) % 0x4000 == 0x200:
        d = desintercalar(d[0x200:])
    return d


def desintercalar(d):
    out = bytearray()
    for b in range(0, len(d), 0x4000):
        bloco = d[b:b + 0x4000]
        meio = len(bloco) // 2
        for i in range(meio):
            out.append(bloco[meio + i])
            out.append(bloco[i])
    return bytes(out)


def faixa_sram(rom):
    """(inicio, fim, tipo) pelo cabecalho; None se nao declara"""
    if rom[0x1B0:0x1B2] != b'RA':
        return None
    ini = int.from_bytes(rom[0x1B4:0x1B8], 'big')
    fim = int.from_bytes(rom[0x1B8:0x1BC], 'big')
    if not (0x200000 <= ini <= fim < 0x400000):
        return None
    return ini, fim, rom[0x1B2]


# -- desmontagem
def instrucao(rom, end):
    if end < 0 or end + 2 > len(rom) or end & 1:
        return None
    for i in _md.disasm(rom[end:end + 10], end, 1):
        try:
            i.operands
        except capstone.CsError:      # nao e instrucao: dado no meio do codigo
            return None
        return i
    return None


def alvo(i):
    """destino de um desvio ou chamada; None se indireto"""
    for o in i.operands:
        if o.address_mode == K.M68K_AM_BRANCH_DISPLACEMENT:
            return i.address + 2 + o.br_disp.disp
        if o.address_mode in DESVIO_ABS and i.mnemonic in ('jsr', 'jmp'):
            return o.imm & 0xFFFFFF
    return None


def sementes(rom, ini, fim, exato=False):
    """instrucoes com uma constante longa dentro da faixa da SRAM"""
    achadas = {}
    base, topo = (ini, fim) if exato else (ini & ~0xFFFF, fim | 1)
    alto = re.compile(re.escape(bytes([0, base >> 16])))
    for achado in alto.finditer(rom):
        p = achado.start()
        if p & 1 or p < 4:
            continue
        v = int.from_bytes(rom[p:p + 4], 'big')
        if not base <= v <= topo:
            continue
        for antes in (2, 4, 6):
            i = instrucao(rom, p - antes)
            if i and p - antes + i.size >= p + 4 and ('$%x' % v) in i.op_str:
                achadas[i.address] = i
                break
    return achadas


# -- fluxo: quais registradores apontam para a SRAM em cada instrucao
REGS_A = [getattr(K, 'M68K_REG_A%d' % n) for n in range(8)]
REGS_D = [getattr(K, 'M68K_REG_D%d' % n) for n in range(8)]
INDIRETO = (K.M68K_AM_REGI_ADDR, K.M68K_AM_REGI_ADDR_POST_INC, K.M68K_AM_REGI_ADDR_PRE_DEC)
COM_BASE = (K.M68K_AM_REGI_ADDR_DISP, K.M68K_AM_AREGI_INDEX_8_BIT_DISP,
            K.M68K_AM_AREGI_INDEX_BASE_DISP)
ARITMETICA = ('add', 'adda', 'addq', 'addi', 'sub', 'suba', 'subq', 'subi')


class Faixa:
    def __init__(self, ini, fim, exato=False):
        """exato: so a faixa pedida (um registrador, como o $A130F1)"""
        if exato:
            self.base, self.topo, self.ini, self.fim = ini, fim, ini, fim
        else:
            self.base, self.topo, self.ini, self.fim = ini & ~0xFFFF, fim | 1, ini & ~1, fim

    def tem(self, v):
        return self.base <= (v & 0xFFFFFF) <= self.topo


def base(o):
    """registrador de endereco usado por um operando de memoria"""
    if o.address_mode in INDIRETO:
        return o.reg
    if o.address_mode in COM_BASE:
        return o.mem.base_reg
    return None


def vale_sram(o, estado, f):
    """o valor do operando fonte e um endereco da SRAM?"""
    if o.address_mode == K.M68K_AM_IMMEDIATE:
        return f.tem(o.imm)
    if o.address_mode in REGISTRADOR:
        return o.reg in estado
    return False


def endereco_sram(o, estado, f):
    """o endereco efetivo do operando (lea, pea) cai na SRAM?"""
    if o.address_mode in DESVIO_ABS:
        return f.tem(o.imm)
    return base(o) in estado


def regs_da_lista(bits):
    return {r for k, r in enumerate(REGS_D + REGS_A) if bits & (1 << k)}


def escreve_na_sram(i, estado, f):
    """tipo da escrita de byte que pode cair na SRAM; None se nao for"""
    m, ops = i.mnemonic, i.operands
    if not ops:
        return None
    if m.startswith('movep') and ops[0].address_mode == K.M68K_AM_NONE:
        return m if base(ops[1]) in estado else None
    if not m.endswith('.b') or m.startswith(('cmp', 'tst', 'btst', 'chk')):
        return None
    if m[0] == 'b' and m[1:3] not in ('se', 'cl', 'ch'):      # bcc
        return None
    d = ops[-1]
    if d.address_mode in DESVIO_ABS:
        return m if f.ini <= (d.imm & 0xFFFFFF) <= f.fim else None
    return m if base(d) is not None and base(d) in estado else None


def grava_word_na_sram(i, estado, f):
    """move/clr de word ou long que pode cair na SRAM"""
    if i.mnemonic not in ('move.w', 'move.l', 'clr.w', 'clr.l'):
        return None
    d = i.operands[-1]
    if d.address_mode in DESVIO_ABS:
        return i.mnemonic if f.ini <= (d.imm & 0xFFFFFF) <= f.fim else None
    return i.mnemonic if base(d) is not None and base(d) in estado else None


def transferir(i, estado):
    """estado depois da instrucao (sem as escritas)"""
    m, ops = i.mnemonic, i.operands
    nome = m.split('.')[0]
    if not ops:
        return estado
    if nome == 'movem':
        if ops[-1].address_mode == K.M68K_AM_NONE:            # da memoria para registradores
            return estado - regs_da_lista(ops[-1].register_bits)
        return estado
    if nome == 'exg':
        a, b = ops[0].reg, ops[1].reg
        novo = set(estado) - {a, b}
        if a in estado:
            novo.add(b)
        if b in estado:
            novo.add(a)
        return frozenset(novo)
    d = ops[-1]
    if d.address_mode not in REGISTRADOR:
        return estado
    r = d.reg
    fonte = ops[0] if len(ops) > 1 else None
    if nome in ('lea',):
        aponta = endereco_sram(fonte, estado, i.f)
    elif nome in ('move', 'movea') and m.endswith('.l'):
        aponta = vale_sram(fonte, estado, i.f)
    elif nome in ARITMETICA and m[-2:] in ('.l', '.w') and r in REGS_A + REGS_D:
        # ponteiro + deslocamento, ou deslocamento + base da SRAM (SGDK)
        soma_base = nome.startswith('add') and fonte is not None and vale_sram(fonte, estado, i.f)
        aponta = soma_base or (r in estado and (fonte is None or fonte.address_mode != K.M68K_AM_NONE))
    elif nome in ('tst', 'cmp', 'cmpa', 'cmpi', 'btst'):
        return estado
    else:
        aponta = False
    return estado | {r} if aponta else estado - {r}


def analisar_fluxo(rom, sementes_, f, profundidade=PROFUNDIDADE, words=None, words_todas=False):
    """percorre a partir das sementes guardando o estado em cada endereco.
    words: dicionario que recebe as escritas de word da funcao da semente"""
    vistos = {}                     # endereco -> estado ja visto (uniao)
    achados = {}
    pilha = [(s, frozenset(), profundidade) for s in sementes_]
    passos = 0
    while pilha and passos < 50000:
        end, estado, prof = pilha.pop()
        while True:
            passos += 1
            antes = vistos.get(end)
            if antes is not None and estado <= antes:
                break
            vistos[end] = estado | (antes or frozenset())
            i = instrucao(rom, end)
            if i is None:
                break
            i.f = f
            tipo = escreve_na_sram(i, estado, f)
            if tipo:
                achados[i.address] = (tipo, i)
            elif words is not None and (words_todas or prof == profundidade):
                tipo = grava_word_na_sram(i, estado, f)
                if tipo:
                    words[i.address] = (tipo, i)
            m = i.mnemonic
            nome = m.split('.')[0]
            dest = alvo(i)
            if nome in ('bsr', 'jsr'):
                if dest is not None and prof > 0 and estado:
                    pilha.append((dest, estado, prof - 1))
            elif dest is not None:
                pilha.append((dest, transferir(i, estado), prof))
            if nome in FIM:
                break
            estado = transferir(i, estado)
            end += i.size
    return achados


def analisar_faixa(rom, ini, fim, exato=False):
    """escritas de byte que podem cair em [ini, fim]"""
    return analisar_fluxo(rom, sementes(rom, ini, fim, exato), Faixa(ini, fim, exato))


def analisar_eeprom(rom):
    """escritas de byte e de word nos pinos de um EEPROM ($200000-$3FFFFF).
    As de word entram em qualquer funcao: o jogo mexe nos pinos pouco, e uma
    escrita que faltar deixa o chip sem um passo do protocolo."""
    f = Faixa(0x200000, 0x3FFFFF)
    words = {}
    escritas = analisar_fluxo(rom, sementes(rom, 0x200000, 0x3FFFFF), f, words=words, words_todas=True)
    return escritas, words


def analisar(rom):
    r = {'tam': len(rom), 'sram': faixa_sram(rom), 'sementes': 0, 'escritas': {}, 'words': {}}
    ini, fim = (r['sram'][0], r['sram'][1]) if r['sram'] else (0x200000, 0x20FFFF)
    f = Faixa(ini, fim)
    sem = sementes(rom, ini, fim)
    r['sementes'] = len(sem)
    r['escritas'] = analisar_fluxo(rom, sem, f, words=r['words'])
    return r


# -- saida
def resumo(caminho):
    rom = carregar(caminho)
    r = analisar(rom)
    tipos = Counter(t for t, _ in r['escritas'].values())
    return r, tipos


def classe(r):
    s = r['sram']
    if s and s[1] - s[0] < 16:
        return 'eeprom'
    if s and r['tam'] > 0x200000 and s[0] < r['tam']:
        return 'sram+rom>2MB'
    if s and r['escritas']:
        return 'sram ok'
    if s:
        return 'sram sem escrita'
    if r['escritas']:
        return 'sem cabecalho'
    return None


def main():
    if '--cartao' in sys.argv:
        raiz = sys.argv[sys.argv.index('--cartao') + 1]
        total, contagem, kinds = 0, Counter(), Counter()
        linhas = []
        for pasta, _, arqs in os.walk(os.path.join(raiz, 'TECTOY', 'ROM')):
            for a in sorted(arqs):
                if not a.lower().endswith(EXTENSOES):
                    continue
                total += 1
                cam = os.path.join(pasta, a)
                rom = carregar(cam)
                if faixa_sram(rom) is None and b'\x00\x20\x00\x01' not in rom and b'\x00\x20\x00\x00' not in rom:
                    continue
                r = analisar(rom)
                c = classe(r)
                if not c:
                    continue
                contagem[c] += 1
                t = Counter(k for k, _ in r['escritas'].values())
                kinds.update(t)
                linhas.append('%-16s %-48s sem %3d  escritas %3d  %s' % (
                    c, os.path.relpath(cam, raiz)[:48], r['sementes'], len(r['escritas']),
                    ' '.join('%s=%d' % kv for kv in sorted(t.items()))))
        print('\n'.join(linhas))
        print('\nROMs: %d' % total)
        for c, n in contagem.most_common():
            print('  %-18s %d' % (c, n))
        print('instrucoes:', dict(kinds.most_common()))
        return
    for cam in sys.argv[1:]:
        r, tipos = resumo(cam)
        print('%s: %d bytes, SRAM %s, %d sementes' % (cam, r['tam'], r['sram'] and
              '%06X-%06X tipo %02X' % r['sram'], r['sementes']))
        for end in sorted(r['escritas']):
            tipo, i = r['escritas'][end]
            print('   %06X  %-8s %s' % (end, i.mnemonic, i.op_str))


if __name__ == '__main__':
    main()
