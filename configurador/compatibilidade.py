"""compatibilidade.py - o que se sabe de um jogo no Mega Drive de 2017
(RK2500 com o GhuLoader) antes de jogar.

Tres niveis: NAO_RODA (falta hardware no console), TALVEZ (o cartucho
original tinha hardware extra que o console nao imita) e LIMITE (roda, mas
sem alguma coisa). As listas de cartuchos especiais seguem o Genesis Plus GX
(core/cart_hw/md_cart.c e eeprom_i2c.c); o resto vem dos testes no console
(docs/hardware.md e todo.md).
"""
import os
import re
import struct

import eeprom

NAO_RODA, TALVEZ, LIMITE = 'nao', 'talvez', 'limite'
TITULOS = {NAO_RODA: 'Não roda neste console', TALVEZ: 'Pode não rodar', LIMITE: 'Roda com limite'}
GRAVIDADE = {NAO_RODA: 3, TALVEZ: 2, LIMITE: 1}

ROM_MAX = 0x780000          # o que cabe na SDRAM depois do menu (comum/jogo.c)
RESIDENTE = 0x4E0000        # dali para cima mora o GhuLoader (comum/patches.h)

# protecao ou mapeador do cartucho: (checksum do cabecalho, soma das words
# depois de $200, nome, tipo). Fora os que o Genesis Plus GX marca como ROM
# ja corrigida, que nao dependem do hardware.
HARDWARE_EXTRA = [
    (0x0000, 0x06ab, 'Funny World & Balloon Boy', 'mapeador'),
    (0xffff, 0xf863, 'Whac-a-Critter - Mallet Legend', 'mapeador'),
    (0xffff, 0x44fb, 'Earth Defense', 'mapeador'),
    (0x0000, 0xc0cd, 'Tom Clown', 'mapeador'),
    (0x3296, 0x2370, '1800-in-1', 'mapeador'),
    (0xe43c, 0x886f, 'Golden Mega 250-in-1', 'mapeador'),
    (0x0000, 0x2326, 'Radica', 'mapeador'),
    (0x24f4, 0xfc84, 'Radica', 'mapeador'),
    (0xd951, 0x78d0, 'Radica', 'mapeador'),
    (0x0000, 0x1f25, 'Radica', 'mapeador'),
    (0x1add, 0xa838, 'Radica', 'mapeador'),
    (0x104f, 0x32e9, 'Radica', 'mapeador'),
    (0x0000, 0x1f7f, 'Radica', 'mapeador'),
    (0x9490, 0x8180, 'Tenchi wo Kurau III - Chinese Fighter', 'protecao'),
    (0x4eb9, 0x5d8b, 'Top Fighter', 'protecao'),
    (0x00ff, 0x5d34, 'Soul Edge VS Samurai Spirits', 'protecao'),
    (0x0404, 0x1b40, 'Mulan', 'protecao'),
    (0x47f9, 0x17e5, 'Pocket Monsters II', 'protecao'),
    (0x0000, 0x507c, 'Lion King 3', 'protecao'),
    (0x0000, 0x7d6e, 'Super King Kong 99', 'protecao'),
    (0x0000, 0x16dc, 'Super Donkey Kong 99', 'protecao'),
    (0x0000, 0x6ff8, 'Gunfight 3-in-1', 'protecao'),
    (0x0000, 0x843c, 'Pokemon Stadium', 'protecao'),
    (0x0000, 0xc2f0, 'Tekken 3 Special', 'protecao'),
    (0xffff, 0x1d9b, 'Lion King 2', 'protecao'),
    (0x0000, 0x8ec8, 'Squirrel King', 'protecao'),
    (0x2020, 0xed9c, 'Tiny Toon Adventures 3', 'protecao'),
    (0x30b9, 0x1c2a, 'Barver Battle Saga', 'protecao'),
    (0x6001, 0x0211, 'Shui Hu Zhuan', 'protecao'),
    (0xffff, 0x5d98, 'Feng Shen Ying Jie Chuan', 'protecao'),
    (0x0000, 0x2d5c, 'Chao Ji Mahjong Club', 'protecao'),
    (0x0000, 0x7037, 'Ma Jiang Qing Ren', 'protecao'),
    (0x0000, 0x3b95, 'Du Shen Zhi Meng Huan Poker', 'protecao'),
    (0x0000, 0x9dc4, 'Feng Kuang Tao Hua Yuan', 'protecao'),
    (0xfb40, 0x4bed, '16 Tiles Mahjong', 'protecao'),
    (0xffff, 0x0903, '16 Tiles Mahjong II', 'protecao'),
    (0x0000, 0x1585, 'Thunderbolt II', 'protecao'),
    (0xffff, 0xd7b0, 'Chao Ji Poker', 'protecao'),
    (0x0000, 0x16cd, 'Super Bubble Bobble', 'protecao'),
    (0x0000, 0xed61, 'The Battle of Red Cliffs', 'protecao'),
    (0x0000, 0x1a28, 'Smart Mouse', 'protecao'),
    (0x0000, 0x71e1, 'Sichuan Style Mahjong', 'protecao'),
    (0x0000, 0x2288, 'Mighty Morphin Power Rangers - The Fighting Edition', 'protecao'),
    (0x0080, 0x3dba, 'Super Magican', 'protecao'),
    (0xffff, 0xd472, 'Ya-Se Chuanshuo', 'protecao'),
    (0x0000, 0xf8d9, '777 Casino', 'protecao'),
    (0x0000, 0x19ff, 'Wu Kong Wai Zhuan', 'protecao'),
    (0x0000, 0x0c5b, 'Soul Blade', 'protecao'),
    (0xffff, 0xd41d, 'Shi San Zhang Ma Jiang', 'protecao'),
    (0xffff, 0x6fdd, 'Rockman X3', 'protecao'),
    (0x0000, 0xd0a0, "King of Fighter '98", 'protecao'),
    (0x6cca, 0x2395, 'Rock Heaven', 'protecao'),
    (0x3547, 0xa3da, 'Rock World', 'protecao'),
    (0x0000, 0x9d0e, 'Rockman X3', 'protecao'),
    (0xffff, 0x0474, 'Super Mario 2 1998', 'protecao'),
    (0x2020, 0xb4eb, 'Super Mario World', 'protecao'),
    (0x0000, 0x021e, "King of Fighter '99", 'protecao'),
    (0xd6fc, 0x1eb1, 'Pocket Monster', 'protecao'),
    (0xd6fc, 0x6319, 'Pocket Monster', 'protecao'),
    (0x7f7f, 0x2aad, "A Bug's Life", 'protecao'),
    (0x0000, 0xf9d1, 'Game no Kanzume Otokuyou', 'mapeador'),
    (0xffff, 0x3632, 'Top Shooter', 'mapeador'),
]
_CHECKSUMS_EXTRA = {c for c, _, _, _ in HARDWARE_EXTRA}

# J-Cart: duas portas de controle no proprio cartucho. (codigo do cartucho,
# primeiro long da ROM, checksum do cabecalho); 0 = nao confere
J_CART = [
    ('T-120106', 0, 0),                     # Brian Lara Cricket
    ('00000000', 0x444e4c44, 0x168B),       # Micro Machines Military
    ('00000000', 0x444e4c44, 0x165E),       # Micro Machines 96
    ('T-120096', 0, 0),                     # Micro Machines 2
    ('T-120146', 0, 0),                     # Brian Lara Cricket 96, Shane Warne Cricket
    ('00000000', 0xfffffffc, 0x168B),       # Super Skidmarks
    ('00000000', 0xfffffffc, 0x165E),       # Pete Sampras Tennis (prototipo)
    ('T-120066', 0, 0),                     # Pete Sampras Tennis
    ('T-123456', 0, 0),                     # Pete Sampras Tennis 96
    ('XXXXXXXX', 0, 0xDF39),                # Pete Sampras Tennis 96 (prototipo)
]

# achados nos testes do console, pelo nome do arquivo
CONHECIDOS = [
    (re.compile(r'^x-men\s*([\(\[.]|$)', re.I), LIMITE,
     'Numa fase, o jogo pede para apertar Reset, e o Reset deste console apaga a memória: '
     'não dá para passar dali.'),
    (re.compile(r'turma da m[oô]nica na terra dos monstros', re.I), LIMITE,
     'Às vezes uma nota do som fica tocando até o próximo efeito. Acontece também sem o '
     'patch: parece ser do console.'),
]


def _texto(c, ini, fim):
    return c[ini:fim].decode('latin-1', 'replace')


def _confere(cab, codigo, primeiro, checksum):
    return (codigo in _texto(cab, 0x180, 0x18E) and (not primeiro or struct.unpack('>I', cab[:4])[0] == primeiro)
            and (not checksum or struct.unpack('>H', cab[0x18E:0x190])[0] == checksum))


def j_cart(cab):
    return any(_confere(cab, *j) for j in J_CART)


def mapeador_proprio(cab):
    """nome do mapeador de cartucho que o console nao tem (pelo cabecalho), ou None"""
    console, domestico = _texto(cab, 0x100, 0x110), _texto(cab, 0x120, 0x150)
    internacional, produto = _texto(cab, 0x150, 0x180), _texto(cab, 0x180, 0x18E)
    soma = struct.unpack('>H', cab[0x18E:0x190])[0]
    if any(n in internacional for n in ('DEMONS OF ASTEBORG', 'ASTEBROS')) or \
            any(n in domestico for n in ('DAEMON CLAW', 'Real Bout Fatal Fury Genesis Lite')):
        return 'Everdrive'
    if 'SEGA SSF' in console or 'SEGA MEGASD' in console:
        return 'Everdrive ou MegaSD'
    if 'T-5740' in produto:
        return 'Pier Solar'
    if produto.startswith('SF') and any(n in produto for n in ('001', '002', '004')):
        return 'Super Fighter Team'
    if produto.startswith('GM') and ('00000000-42' in produto or
                                     ('00000000-00' in produto and soma in (0xcdf5, 0x6bd5, 0x45c1, 0x2284))):
        return 'cartucho com memória flash'
    if 'COLOCODX' in internacional:
        return 'ColocoDX'
    return None


def soma_real(rom):
    """a soma de words depois do cabecalho, como o checksum do Mega Drive"""
    d = rom[0x200:] + (b'\0' if len(rom) & 1 else b'')
    return sum(struct.unpack('>%dH' % (len(d) // 2), d)) & 0xFFFF


def _sistema(caminho, cab):
    """'32X', 'Pico', 'Master System' ou None (Mega Drive)"""
    console = _texto(cab, 0x100, 0x110)
    if 'SEGA 32X' in console:
        return '32X'
    if 'SEGA PICO' in console:
        return 'Pico'
    if 'SEGA' in console:
        return None
    with open(caminho, 'rb') as f:
        inicio = f.read(0x8000)
    if any(inicio[p:p + 8] == b'TMR SEGA' for p in (0x7FF0, 0x3FF0, 0x1FF0)):
        return 'Master System'
    return None


def avaliar(caminho, cab, tam_rom, ler_rom=None):
    """(nivel, texto) do que se sabe do jogo neste console, ou None se nada.
    ler_rom: funcao que devolve a ROM inteira, so chamada quando o checksum
    do cabecalho bate com um cartucho de hardware extra."""
    sistema = _sistema(caminho, cab)
    if sistema:
        return NAO_RODA, 'É um jogo de %s, e o console só roda Mega Drive.' % sistema
    if cab[0x1C8:0x1CA] == b'SV':
        return NAO_RODA, 'O jogo usa o chip SVP do cartucho, que o console não tem.'
    if tam_rom > ROM_MAX:
        mb = ('%.1f' % (tam_rom / 1048576)).replace('.', ',')
        return NAO_RODA, 'A ROM tem %s MB, e o console carrega até 7,5 MB.' % mb
    mapeador = mapeador_proprio(cab)
    if mapeador:
        return TALVEZ, 'O cartucho usa um mapeador próprio (%s), que o console não imita.' % mapeador
    if ler_rom and struct.unpack('>H', cab[0x18E:0x190])[0] in _CHECKSUMS_EXTRA:
        rom = ler_rom()
        soma = soma_real(rom)
        chk = struct.unpack('>H', cab[0x18E:0x190])[0]
        for c, s, _, tipo in HARDWARE_EXTRA:
            if (c, s) == (chk, soma):
                return TALVEZ, ('O cartucho original tem uma proteção contra cópia que o console não imita.'
                                if tipo == 'protecao' else
                                'O cartucho usa um mapeador próprio, que o console não imita.')
    achados = []
    if tam_rom > RESIDENTE:
        achados.append((LIMITE, 'A ROM passa de 4,8 MB e ocupa a memória do GhuLoader: sem save no cartão '
                                'e sem cheats.'))
    ee = eeprom.detectar(cab)
    if ee and not ee.suportado:
        achados.append((LIMITE, 'Salva num chip EEPROM de placa %s, que o GhuLoader ainda não imita: não '
                                'salva.' % ee.nome_placa))
    if j_cart(cab):
        achados.append((LIMITE, 'O cartucho tinha duas portas de controle a mais (J-Cart): o 3º e o 4º '
                                'jogador ficam de fora.'))
    nome = os.path.basename(caminho)
    achados += [(nivel, t) for padrao, nivel, t in CONHECIDOS if padrao.search(nome)]
    if not achados:
        return None
    return max((n for n, _ in achados), key=GRAVIDADE.get), ' '.join(t for _, t in achados)
