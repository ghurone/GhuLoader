"""desmontador.py - acha o codigo 68000 de uma ROM do Mega Drive.

Descida recursiva a partir dos vetores, mais heuristicas para funcoes
chamadas por ponteiro e tabelas de switch do gcc. Usado pelo analisador de
DMA; o gerador de fonte assembly (fora do repositorio) usa o mesmo codigo.
"""
import capstone
from capstone import m68k as M

TERM = ('rts', 'rte', 'rtr', 'jmp', 'bra', 'illegal')
PRO = {0x48e7, 0x4e56, 0x4fef, 0x514f, 0x598f, 0x518f} | {0x2f00 + r for r in range(16)}
FIRST_BYTES = {0x30, 0x20, 0x10, 0x22, 0x32, 0x12, 0x70, 0x72, 0x74, 0x76, 0x4a, 0x42,
               0x48, 0x33, 0x13, 0x23, 0x41, 0x43, 0x45, 0x47, 0x49, 0x4b, 0x4d, 0x4e,
               0x61, 0x60, 0x2f, 0x40, 0x46, 0x08, 0x02, 0x00, 0x0c, 0x24, 0x26, 0x28,
               0x2a, 0x2c, 0x2e, 0x34, 0x36, 0x38, 0x3a, 0x3c, 0x3e}


class Mem:
    """bytes enderecados pelo endereco de execucao (base + deslocamento)"""
    def __init__(self, data, base):
        self.data, self.base = data, base

    def __getitem__(self, k):
        if isinstance(k, slice):
            return self.data[k.start - self.base:k.stop - self.base]
        return self.data[k - self.base]

    def __len__(self):
        return self.base + len(self.data)


class Disasm:
    def __init__(self, data, rom_end, extra_entries):
        self.d = data
        self.end = rom_end
        self.lo = 0x200 if data.base == 0 else data.base
        self.md = capstone.Cs(capstone.CS_ARCH_M68K,
                              capstone.CS_MODE_BIG_ENDIAN | capstone.CS_MODE_M68K_000)
        self.md.detail = True
        self.cache = {}
        self.code = {}          # addr -> insn
        self.entries = set()    # inicio de funcoes / alvos de chamada
        self.tables = {}        # addr tabela -> (base, [alvos])
        self.extra = set(extra_entries)

    def u16(self, a): return int.from_bytes(self.d[a:a + 2], 'big')
    def u32(self, a): return int.from_bytes(self.d[a:a + 4], 'big')

    def dis(self, a):
        if a not in self.cache:
            ins = next(self.md.disasm(self.d[a:a + 12], a), None)
            if ins is not None and ins.id == 0:   # opcode que o capstone nao reconhece
                ins = None
            self.cache[a] = ins
        return self.cache[a]

    @staticmethod
    def base(mn): return mn.split('.')[0]

    def info(self, ins):
        """retorna (alvo_de_fluxo, [referencias], eh_chamada)"""
        a, mn = ins.address, ins.mnemonic
        tgt, refs = None, []
        for op in ins.operands:
            if op.type == M.M68K_OP_BR_DISP:
                tgt = a + 2 + op.br_disp.disp
            elif op.type == M.M68K_OP_MEM and op.address_mode in (M.M68K_AM_PCI_DISP, M.M68K_AM_PCI_INDEX_8_BIT_DISP):
                t = a + 2 + op.mem.disp
                if self.base(mn) in ('jsr', 'jmp') and op.address_mode == M.M68K_AM_PCI_DISP:
                    tgt = t
                else:
                    refs.append(t)
            elif op.type == M.M68K_OP_MEM and op.address_mode in (M.M68K_AM_ABSOLUTE_DATA_LONG, M.M68K_AM_ABSOLUTE_DATA_SHORT):
                t = op.imm & 0xffffffff
                if self.base(mn) in ('jsr', 'jmp'):
                    tgt = t
                else:
                    refs.append(t)
        return tgt, refs, self.base(mn) in ('jsr', 'bsr')

    def in_rom(self, a): return self.lo <= a < self.end

    def trace(self, starts):
        work, new = list(starts), False
        while work:
            a = work.pop()
            while self.in_rom(a) and not (a & 1) and a not in self.code:
                ins = self.dis(a)
                if ins is None:
                    break
                self.code[a] = ins
                new = True
                tgt, refs, call = self.info(ins)
                if tgt is not None and self.in_rom(tgt):
                    work.append(tgt)
                    if call:
                        self.entries.add(tgt)
                self.check_switch(ins, work)
                if self.base(ins.mnemonic) in TERM:
                    break
                a += ins.size
        return new

    def check_switch(self, ins, work):
        # gcc: move.w T(pc,dX.l),dY ; jmp T(pc,dY.w)    ou    jmp 2(pc,dX.w) seguido da tabela
        if self.base(ins.mnemonic) != 'jmp':
            return
        op = ins.operands[0]
        if op.type != M.M68K_OP_MEM or op.address_mode != M.M68K_AM_PCI_INDEX_8_BIT_DISP:
            return
        tbl = ins.address + 2 + op.mem.disp
        if tbl in self.tables or not self.in_rom(tbl):
            return
        targets, a, lim = [], tbl, None
        while True:
            if lim is not None and a >= lim:
                break
            off = self.u16(a)
            if off >= 0x8000:
                off -= 0x10000
            t = tbl + off
            if not self.in_rom(t) or t & 1 or off <= 0 or len(targets) > 512:
                break
            targets.append(t)
            lim = t if lim is None else min(lim, t)
            a += 2
        if targets:
            self.tables[tbl] = targets
            work.extend(targets)

    def plausible(self, a, maxlen=6000):
        x, n = a, 0
        while x < self.end and x - a < maxlen:
            if x in self.code:
                return n > 0
            ins = self.dis(x)
            if ins is None:
                return False
            if self.u16(x) <= 0x0007:   # 0000/ori.b #x,dN: tipico de tabela, raro em codigo gcc
                return False
            n += 1
            if self.base(ins.mnemonic) in TERM:
                return True
            x += ins.size
        return False

    def run(self):
        d = self
        starts = set(self.extra)
        if self.d.base == 0:
            starts.add(0x200)
            for v in range(1, 64):
                p = self.u32(v * 4)
                if self.in_rom(p):
                    starts.add(p)
        self.entries |= starts
        self.trace(starts)
        for _ in range(100):
            cand = set()
            for a, i in list(self.code.items()):
                if self.base(i.mnemonic) in TERM:
                    e = a + i.size
                    while e < self.end and self.u16(e) == 0x4e71:
                        e += 2
                    if e < self.end and self.u16(e) == 0 and (e + 2) % 4 == 0:
                        e += 2
                    if self.in_rom(e) and e not in self.code and e not in self.table_bytes() \
                            and (self.u16(e) in PRO or self.u16(e) >> 8 in FIRST_BYTES) and self.plausible(e):
                        cand.add(e)
            for a, i in list(self.code.items()):
                for p in self.info(i)[1]:
                    if self.in_rom(p) and not p & 1 and p not in self.code and self.u16(p) in PRO and self.plausible(p):
                        cand.add(p)
            self.entries |= cand
            if not self.trace(cand):
                break

    def table_bytes(self):
        s = set()
        for t, tg in self.tables.items():
            for k in range(len(tg) * 2):
                s.add(t + k)
        return s
