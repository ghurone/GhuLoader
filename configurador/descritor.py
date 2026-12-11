"""descritor.py - instrucao de escrita de byte -> descritor de 16 bytes
que comum/linha_a.s executa (formato no cabecalho de la).

descrever(words) recebe as words da instrucao (a primeira e o opcode) e
devolve (bytes do descritor, tamanho da instrucao) ou None se a instrucao
nao for uma das que o linha_a.s sabe fazer.
"""
import struct

MOVE, CLR, OR, AND, EOR, ADD, SUB, NOT, NEG, NEGX, BSET, BCLR, BCHG, SCC, MOVEP_W, MOVEP_L, BANCO, \
    DMA_W, DMA_L, SRAM_W, SRAM_L = range(21)
RAPIDO, NENHUMA = 8, 9                    # modos de fonte especiais

BIT = {1: BCHG, 2: BCLR, 3: BSET}
IMEDIATO = {0: OR, 1: AND, 2: SUB, 3: ADD, 5: EOR}
UNARIO = {0x4000: NEGX, 0x4200: CLR, 0x4400: NEG, 0x4600: NOT}
REGISTRADOR = {0x8: OR, 0x9: SUB, 0xB: EOR, 0xC: AND, 0xD: ADD}


def n_extras(modo, reg):
    """words de extensao de um endereco efetivo de byte"""
    if modo in (5, 6):
        return 1
    if modo == 7:
        return {0: 1, 1: 2, 2: 1, 3: 1, 4: 1}.get(reg)
    return 0


def destino_ok(modo, reg):
    """memoria que da para escrever, sem a pilha (a7) andando"""
    if modo in (0, 1):
        return False
    if modo == 7:
        return reg in (0, 1)
    return not (modo in (3, 4) and reg == 7)


def descrever(w):
    op = w[0]
    alto = op >> 12
    dmodo, dreg = (op >> 3) & 7, op & 7
    smodo, sreg, tipo = NENHUMA, 0, None
    extras_fonte = 0

    if (op & 0xF138) == 0x0108:                       # movep
        if not op & 0x80:
            return None                               # memoria -> registrador
        tipo = MOVEP_L if op & 0x40 else MOVEP_W
        desc = bytes([tipo, 4, 0, (op >> 9) & 7, 5, op & 7]) + struct.pack('>H', w[1])
        return desc.ljust(16, b'\0'), 4
    if (op & 0xFF00) == 0x0800 and (op >> 6) & 3:     # bset/bclr/bchg #n,<ea>
        tipo, smodo, sreg, extras_fonte = BIT[(op >> 6) & 3], 7, 4, 1
    elif (op & 0xF100) == 0x0100 and (op >> 6) & 3 and dmodo != 1:   # ... Dn,<ea>
        tipo, smodo, sreg = BIT[(op >> 6) & 3], 0, (op >> 9) & 7
    elif alto == 0 and (op >> 6) & 3 == 0 and (op >> 9) & 7 in IMEDIATO and op & 0x100 == 0:
        if dmodo == 7 and dreg == 4:
            return None                               # ori #,ccr
        tipo, smodo, sreg, extras_fonte = IMEDIATO[(op >> 9) & 7], 7, 4, 1
    elif alto == 1:                                   # move.b
        smodo, sreg = (op >> 3) & 7, op & 7
        dmodo, dreg = (op >> 6) & 7, (op >> 9) & 7
        tipo = MOVE
        extras_fonte = n_extras(smodo, sreg)
        if extras_fonte is None or smodo == 1:
            return None
    elif (op & 0xFFC0) in UNARIO:
        tipo = UNARIO[op & 0xFFC0]
    elif (op & 0xF0C0) == 0x50C0 and dmodo != 1:      # Scc
        tipo, sreg = SCC, (op >> 8) & 15
    elif (op & 0xF0C0) == 0x5000:                     # addq.b / subq.b
        dado = (op >> 9) & 7 or 8
        tipo = SUB if op & 0x100 else ADD
        smodo, sreg = RAPIDO, dado
    elif alto in REGISTRADOR and (op >> 6) & 7 == 4 and dmodo not in (0, 1):
        tipo, smodo, sreg = REGISTRADOR[alto], 0, (op >> 9) & 7
    if tipo is None or not destino_ok(dmodo, dreg):
        return None
    extras_destino = n_extras(dmodo, dreg)
    if extras_destino is None:
        return None
    n = 1 + extras_fonte + extras_destino
    if len(w) < n or n > 6:
        return None
    desc = bytes([tipo, 2 * n, smodo, sreg, dmodo, dreg])
    desc += b''.join(struct.pack('>H', x) for x in w[1:n])
    return desc.ljust(16, b'\0'), 2 * n


def fonte_move(op):
    """move.w/move.l: (longo, modo, registrador, words de extensao da fonte).
    Qualquer fonte menos -(a7) (An tambem); None se nao for move"""
    if op >> 12 not in (2, 3):
        return None
    longo = op >> 12 == 2
    smodo, sreg = (op >> 3) & 7, op & 7
    if smodo == 4 and sreg == 7:
        return None
    extras = (2 if longo else 1) if (smodo, sreg) == (7, 4) else n_extras(smodo, sreg)
    return None if extras is None else (longo, smodo, sreg, extras)


def montar(tipo, w, smodo, sreg, extras_fonte, dmodo, dreg):
    n = 1 + extras_fonte + n_extras(dmodo, dreg)
    if len(w) < n or n > 6:
        return None
    desc = bytes([tipo, 2 * n, smodo, sreg, dmodo, dreg])
    desc += b''.join(struct.pack('>H', x) for x in w[1:n])
    return desc.ljust(16, b'\0'), 2 * n


def descrever_dma(w):
    """move.w/move.l que dispara DMA -> descritor (op DMA_W/DMA_L) ou None.
    Destino: (An), d16(An) ou absoluto"""
    f = fonte_move(w[0])
    dmodo, dreg = (w[0] >> 6) & 7, (w[0] >> 9) & 7
    if f is None or dmodo not in (2, 5, 7) or (dmodo == 7 and dreg not in (0, 1)):
        return None
    longo, smodo, sreg, extras = f
    return montar(DMA_L if longo else DMA_W, w, smodo, sreg, extras, dmodo, dreg)


def descrever_word(w):
    """move ou clr de word/long numa word da SRAM -> descritor (op SRAM_W/SRAM_L)"""
    op = w[0]
    if (op & 0xFFC0) in (0x4240, 0x4280):            # clr.w, clr.l
        longo, smodo, sreg, extras = bool(op & 0x80), NENHUMA, 0, 0
        dmodo, dreg = (op >> 3) & 7, op & 7
    else:
        f = fonte_move(op)
        if f is None:
            return None
        longo, smodo, sreg, extras = f
        dmodo, dreg = (op >> 6) & 7, (op >> 9) & 7
    if not destino_ok(dmodo, dreg) or n_extras(dmodo, dreg) is None:
        return None
    return montar(SRAM_L if longo else SRAM_W, w, smodo, sreg, extras, dmodo, dreg)


def words(rom, end, n=6):
    return [int.from_bytes(rom[end + 2 * k:end + 2 * k + 2], 'big') for k in range(n)]
