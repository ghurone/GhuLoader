"""analisar_dma.py - acha onde cada jogo dispara DMA do 68K para o VDP.

No RK2500, o Z80 lendo o barramento do 68K durante esse DMA corrompe os
dois (docs/video-e-dma.md). O lancador para o Z80 so durante a
instrucao que dispara o DMA; este analisador acha essas instrucoes.

Por funcao (do inicio ate a proxima funcao achada pelo desmontador), em
ordem de endereco e sem seguir desvios:
  porta    o controle do VDP: $C00004/$C00006, An carregado com $C00004 (ou
           $C00000, com deslocamento 4) ou An que recebe na funcao um
           registrador do VDP imediato ($8000-$9FFF). Escrita com (An)+ nao
           conta: e a fila de DMA sendo montada na RAM
  marcas   cada dN e cada variavel da RAM guarda o que tem: 'reg' (comando de
           registrador, $8xxx/$9xxx) ou 'cmd' (endereco com o bit de DMA, $80)
  trecho   comeca num registrador de DMA ($93xx-$97xx) ou numa sequencia de 4
           ou mais escritas seguidas na porta (fila de DMA sendo esvaziada).
           $97 com o bit 7 e DMA fill ou copia: nao le o barramento, fica fora
  disparo  em cada trecho, a ultima escrita na porta com marca 'cmd'; sem
           nenhuma, a ultima da sequencia de 4 ou mais; sem isso, a ultima
           escrita na porta que nao e de registrador ('prov': o comando veio
           da pilha ou de uma variavel, como no DMA_doDmaFast do SGDK)
  protegida a funcao ja pede o barramento do Z80 ($100 em $A11100) e nao
           precisa do gancho. O SGDK pede sem esperar o Z80 soltar; a janela e
           de poucos ciclos e os jogos SGDK rodam certos assim.

Uso: python analisar_dma.py rom.bin [...]
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import desmontador                      # noqa: E402
import analisar_sram as analise          # noqa: E402

CTRL = (0xC00004, 0xC00006)
DADOS = (0xC00000, 0xC00002)
SEQUENCIA = 4
_IMED = re.compile(r'#\$([0-9a-f]+)')
_DREG = re.compile(r'[da][0-7]')            # registradores que guardam marca


def operandos(op_str):
    """separa os operandos sem quebrar d8(An,Xn)"""
    partes, nivel, atual = [], 0, ''
    for ch in op_str:
        if ch == '(':
            nivel += 1
        elif ch == ')':
            nivel -= 1
        if ch == ',' and nivel == 0:
            partes.append(atual.strip())
            atual = ''
        else:
            atual += ch
    if atual.strip():
        partes.append(atual.strip())
    return partes


def imediato(op):
    m = _IMED.fullmatch(op)
    return int(m.group(1), 16) if m else None


def eh_registrador_vdp(v):
    """word $8000-$9FFF ou long com as duas metades assim"""
    if v is None:
        return False
    if v <= 0xFFFF:
        return 0x8000 <= v <= 0x9FFF
    return 0x8000 <= v >> 16 <= 0x9FFF and 0x8000 <= v & 0xFFFF <= 0x9FFF


def eh_comando_dma(v):
    """endereco do VDP com o bit de DMA (CD5): $80 na word baixa"""
    if v is None or eh_registrador_vdp(v):
        return False
    return bool(v & 0x80) or (v > 0xFFFF and bool(v & 0x800000))   # metade alta: antes de um swap


def classe(v):
    return 'reg' if eh_registrador_vdp(v) else 'cmd' if eh_comando_dma(v) else None


def indicio(v):
    """'dma' (registradores de DMA do 68K), 'fill' ($97 com bit 7) ou None"""
    if v is None:
        return None
    ws = ((v >> 16) & 0xFFFF, v & 0xFFFF) if v > 0xFFFF else (v,)
    r = None
    for w in ws:
        if w >> 8 == 0x97:
            return 'fill' if w & 0x80 else 'dma'
        if 0x9300 <= w <= 0x96FF:
            r = 'dma'
    return r


def tem_97(v):
    """o valor traz o registrador 23, o ultimo da preparacao do DMA"""
    if v is None:
        return False
    ws = ((v >> 16) & 0xFFFF, v & 0xFFFF) if v > 0xFFFF else (v,)
    return any(w >> 8 == 0x97 for w in ws)


def reg_base(op):
    """'(a6)' -> ('a6', 0); '$4(a5)' -> ('a5', 4); senao None"""
    m = re.fullmatch(r'(?:(-?\$?[0-9a-f]+))?\((a[0-7])\)', op)
    if not m:
        return None
    d = m.group(1)
    desl = 0 if not d else (-int(d[2:], 16) if d.startswith('-$') else int(d.lstrip('$'), 16))
    return m.group(2), desl


def absoluto(op):
    m = re.fullmatch(r'\$([0-9a-f]+)(?:\.[lw])?', op)
    return int(m.group(1), 16) & 0xFFFFFF if m else None


def carga_an(i):
    """('a1', valor) se a instrucao carrega An; valor None se nao e constante"""
    ops = operandos(i.op_str)
    base = i.mnemonic.split('.')[0]
    if len(ops) != 2 or not re.fullmatch(r'a[0-7]', ops[1]) or base not in ('lea', 'movea', 'move'):
        return None
    v = absoluto(ops[0]) if base == 'lea' else imediato(ops[0])
    return ops[1], (v & 0xFFFFFF if v is not None else None)


class Funcao:
    def __init__(self, inss):
        self.inss = inss
        carregadas = {c[0] for c in map(carga_an, inss) if c}
        self.de_fora = set()                 # An que vem do chamador e recebe registrador do VDP
        for i in inss:
            ops = operandos(i.op_str)
            if len(ops) == 2 and eh_registrador_vdp(imediato(ops[0])):
                rb = reg_base(ops[1])
                if rb and rb[1] == 0 and rb[0] not in carregadas:
                    self.de_fora.add(rb[0])
        self.an = {}

    def porta(self, op):
        """'ctrl', 'dados' ou None, com as An carregadas ate aqui"""
        a = absoluto(op)
        if a is None:
            rb = reg_base(op)
            if not rb:
                return None
            if rb[0] in self.an:
                a = None if self.an[rb[0]] is None else self.an[rb[0]] + rb[1]
            elif rb[0] in self.de_fora and rb[1] == 0:
                return 'ctrl'
        if a is None:
            return None
        return 'ctrl' if a in CTRL else 'dados' if a in DADOS else None

    def protegida(self):
        """pede o barramento do Z80: #$100 em $A11100, direto ou por An"""
        regs = {c[0] for c in map(carga_an, self.inss) if c and c[1] == 0xA11100}
        for i in self.inss:
            ops = operandos(i.op_str)
            if len(ops) == 2 and imediato(ops[0]) == 0x100:
                if absoluto(ops[1]) == 0xA11100 or (reg_base(ops[1]) or ('', 1))[0] in regs:
                    return True
        return False

    def disparos(self):
        """[(instrucao, certeza)] - certeza: 'cmd' ou 'fila'"""
        marca = {}                  # 'd0' ou endereco de RAM -> 'reg' / 'cmd'
        pilha = []                  # marcas empilhadas com move dN,-(a7)
        achados = []
        tipo = None                 # None, 'dma', 'fill'
        melhor = None               # (instrucao, certeza) do trecho
        ultima = None               # ultima escrita na porta que pode ser o comando
        seguidas = []               # escritas seguidas na porta
        apos_97 = False             # a preparacao ja terminou: o que vem e comando

        def fecha():
            nonlocal melhor, ultima
            if tipo != 'fill' and melhor:
                achados.append(melhor)
            elif tipo == 'dma' and ultima:
                achados.append((ultima, 'prov'))     # comando vindo da pilha ou da RAM
            melhor = ultima = None

        self.an = {}
        for i in self.inss:
            mn = i.mnemonic
            base, tam = (mn.split('.') + [''])[:2]
            if base == 'movea':
                base = 'move'
            ops = operandos(i.op_str)
            vals = [imediato(o) for o in ops]
            c = carga_an(i)
            if c:
                self.an[c[0]] = c[1]
            # ler o status (esperar o DMA acabar) fecha o trecho
            if base in ('move', 'btst', 'tst') and ops and self.porta(ops[0]) == 'ctrl' and \
                    (len(ops) == 1 or self.porta(ops[-1]) != 'ctrl'):
                fecha()
                tipo = None
                seguidas = []
                continue
            ind = next((indicio(v) for v in vals if indicio(v)), None)
            if ind == 'fill':
                melhor = ultima = None          # o trecho era de DMA fill
                tipo = 'fill'
            elif ind:
                if melhor or apos_97:
                    fecha()                     # o DMA anterior ja tinha disparado
                ultima = None                   # o que veio antes era registrador
                tipo = ind
            if ind:
                apos_97 = any(tem_97(v) for v in vals)
            destino = ops[-1] if ops else ''
            p = self.porta(destino) if base == 'move' and len(ops) == 2 else None
            # marcas
            if _DREG.fullmatch(destino) and base not in ('cmp', 'cmpi', 'tst', 'btst', 'move') or \
                    (base == 'move' and _DREG.fullmatch(destino)):
                v = vals[0] if ops else None
                if base == 'move' and tam in ('w', 'l'):
                    if v is not None:
                        marca[destino] = 'reg' if eh_registrador_vdp(v) else 'cmd' if eh_comando_dma(v) else None
                    elif _DREG.fullmatch(ops[0]):
                        marca[destino] = marca.get(ops[0])
                    else:
                        a = absoluto(ops[0])
                        marca[destino] = marca.get(a)
                elif base == 'or' and _DREG.fullmatch(ops[0]):
                    if marca.get(ops[0]) == 'cmd':
                        marca[destino] = 'cmd'
                elif base in ('ori', 'or', 'bset', 'add', 'addi') and v is not None:
                    if eh_registrador_vdp(v):
                        marca[destino] = 'reg'
                    elif (base == 'bset' and v == 7) or eh_comando_dma(v):
                        marca[destino] = 'cmd'
                elif base == 'lea' and re.match(r'-?\$[0-9a-f]+\(a[0-7]\)', ops[0]):
                    d16 = int(ops[0].split('(')[0].replace('$', ''), 16) & 0xFFFF
                    marca[destino] = 'reg' if 0x8000 <= d16 <= 0x9FFF else None
                elif base in ('moveq', 'clr', 'add', 'addi', 'sub', 'subi', 'ext', 'neg', 'mulu', 'divu', 'lea'):
                    marca[destino] = None
            if base == 'move' and len(ops) == 2 and destino == '-(a7)':
                pilha.append(marca.get(ops[0]) if _DREG.fullmatch(ops[0]) else classe(vals[0]))
            a = absoluto(destino) if base == 'move' and len(ops) == 2 else None
            if a is not None and self.porta(destino) is None:
                v = vals[0]
                if v is not None and tam == 'l':
                    marca[a], marca[a + 2] = classe(v >> 16), classe(v & 0xFFFF)
                elif v is not None:
                    marca[a] = classe(v)
                elif _DREG.fullmatch(ops[0]):
                    marca[a] = marca.get(ops[0])
                    if tam == 'l':
                        marca[a + 2] = marca.get(ops[0])
                else:
                    marca[a] = marca.get(absoluto(ops[0]))
            # escritas na porta
            if p == 'dados':
                fecha()
                tipo = None
                seguidas = []
                continue
            if p != 'ctrl':
                if base not in ('dbra', 'dbf'):
                    seguidas = []
                continue
            seguidas.append(i)
            if len(seguidas) >= SEQUENCIA and tipo is None:
                tipo = 'dma'
            fonte = ops[0]
            v = vals[0]
            if eh_registrador_vdp(v):
                continue
            if fonte == '(a7)+':
                m = pilha.pop() if pilha else None
            else:
                m = 'cmd' if eh_comando_dma(v) else marca.get(fonte) if _DREG.fullmatch(fonte) \
                    else marca.get(absoluto(fonte))
            if tipo and m != 'reg' and v is None:
                ultima = i
            if tipo and m == 'cmd':
                melhor = (i, 'cmd')
            elif tipo and len(seguidas) >= SEQUENCIA and m != 'reg' and v is None and \
                    (not melhor or melhor[1] == 'fila'):
                melhor = (i, 'fila')
        fecha()
        return achados


def funcoes(rom):
    dz = desmontador.Disasm(desmontador.Mem(rom, 0), len(rom), [])
    dz.run()
    entradas = sorted(dz.entries)
    codigo = sorted(dz.code)
    k = 0
    for n, e in enumerate(entradas):
        fim = entradas[n + 1] if n + 1 < len(entradas) else len(rom)
        while k < len(codigo) and codigo[k] < e:
            k += 1
        inss = []
        j = k
        while j < len(codigo) and codigo[j] < fim:
            inss.append(dz.code[codigo[j]])
            j += 1
        if inss:
            yield e, Funcao(inss)


# o Z80 grava o banco ($6000) para ler a ROM: ld (6000h),a, ou ld hl,6000h
# seguido de ld (hl),r. Sem isso ele nunca le a ROM e nao disputa com o DMA
BANCO_Z80 = (re.compile(rb'\x32\x00\x60'), re.compile(rb'\x21\x00\x60[\x00-\xff]{0,6}[\x70-\x75\x77]'))


def z80_usa_banco(rom):
    return any(p.search(bytes(rom)) for p in BANCO_Z80)


def analisar(rom):
    """([(endereco, texto, funcao, certeza)], [funcoes ja protegidas])"""
    disparos, protegidas = [], []
    for e, f in funcoes(rom):
        d = f.disparos()
        if not d:
            continue
        if f.protegida():
            protegidas.append(e)
        disparos += [(i.address, '%s %s' % (i.mnemonic, i.op_str), e, c) for i, c in d]
    return disparos, protegidas


def main():
    for c in sys.argv[1:]:
        rom = analise.carregar(c)
        d, p = analisar(rom)
        print('== %s: %d disparos, %d funcoes ja protegidas' % (os.path.basename(c), len(d), len(p)))
        for end, texto, e, cert in d:
            print('   %06X  %-34s %-4s (funcao %06X)' % (end, texto, cert, e))
        if p:
            print('   protegidas: ' + ' '.join('%06X' % e for e in p))


if __name__ == '__main__':
    main()
