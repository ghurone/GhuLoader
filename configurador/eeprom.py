"""eeprom.py - jogos que salvam num EEPROM serial (I2C) em vez de SRAM.

O boot loader imita o chip (comum/linha_a.s); daqui saem os pinos e o tipo
do chip de cada jogo, para o .PAT. A lista de jogos, placas e chips segue a
do Genesis Plus GX (core/cart_hw/eeprom_i2c.c).

Placas que funcionam: Sega, EA e Acclaim 16M, com o chip em $200000-$3FFFFF.
Acclaim 32M e Codemasters ainda nao: a leitura do chip passa por troca de
banco com a ROM ou pelo J-Cart.
"""

# pinos: bit do SCL, bit do SDA escrito, bit do SDA lido, so o byte impar chega ao chip
PLACAS = {
    'sega': (1, 0, 0, 1),
    'ea': (6, 7, 7, 1),
    'acclaim16': (1, 0, 1, 0),
}
NOMES_PLACA = {'sega': 'Sega', 'ea': 'EA', 'acclaim16': 'Acclaim', 'acclaim32': 'Acclaim de 32 Mbit',
               'codemasters': 'Codemasters'}

# bits de endereco (7 = X24C01, so 7 bits e o R/W), tamanho - 1, pagina - 1
CHIPS = {
    'X24C01': (7, 0x7F, 0x03),
    'X24C02': (8, 0xFF, 0x03),
    '24C02': (8, 0xFF, 0x07),
    '24C04': (8, 0x1FF, 0x0F),
    '24C08': (8, 0x3FF, 0x0F),
    '24C16': (8, 0x7FF, 0x0F),
    '24C65': (16, 0x1FFF, 0x3F),
}

# codigo do cartucho (dentro de $180-$18D), placa e chip. Os codigos com
# espaco na frente tem versao modificada para SRAM, que nao usa o chip.
JOGOS = [
    ('T-50176', 'ea', 'X24C01'),        # Rings of Power
    ('T-50396', 'ea', 'X24C01'),        # NHLPA Hockey 93
    ('T-50446', 'ea', 'X24C01'),        # John Madden Football 93
    ('T-50516', 'ea', 'X24C01'),        # John Madden Football 93 (Championship Edition)
    ('T-50606', 'ea', 'X24C01'),        # Bill Walsh College Football
    (' T-12046', 'sega', 'X24C01'),     # Mega Man: The Wily Wars
    (' T-12053', 'sega', 'X24C01'),     # Rockman Mega World
    ('MK-1215', 'sega', 'X24C01'),      # Evander Holyfield's Real Deal Boxing
    ('MK-1228', 'sega', 'X24C01'),      # Greatest Heavyweights
    ('G-5538', 'sega', 'X24C01'),       # Greatest Heavyweights (Japao)
    ('PR-1993', 'sega', 'X24C01'),      # Greatest Heavyweights (prototipo)
    (' G-4060', 'sega', 'X24C01'),      # Wonder Boy in Monster World
    ('00001211', 'sega', 'X24C01'),     # Sports Talk Baseball
    ('00004076', 'sega', 'X24C01'),     # Honoo no Toukyuuji Dodge Danpei
    ('G-4524', 'sega', 'X24C01'),       # Ninja Burai Densetsu
    ('00054503', 'sega', 'X24C01'),     # Game Toshokan
    ('T-81033', 'acclaim16', 'X24C02'),  # NBA Jam (Japao)
    ('T-081326', 'acclaim16', 'X24C02'),  # NBA Jam
    ('T-081276', 'acclaim32', '24C02'),  # NFL Quarterback Club
    ('T-81406', 'acclaim32', '24C04'),   # NBA Jam Tournament Edition
    ('T-081586', 'acclaim32', '24C16'),  # NFL Quarterback Club 96
    ('T-81476', 'acclaim32', '24C65'),   # Frank Thomas Big Hurt Baseball
    ('T-81576', 'acclaim32', '24C65'),   # College Slam
    ('T-120106', 'codemasters', '24C08'),  # Brian Lara Cricket
    ('T-120096', 'codemasters', '24C16'),  # Micro Machines 2
    ('T-120146', 'codemasters', '24C65'),  # Brian Lara Cricket 96, Shane Warne Cricket
]
# Codemasters com "00000000" no codigo: primeiro long da ROM, checksum do cabecalho e chip
CODEMASTERS_SEM_CODIGO = [
    (0x444e4c44, 0x168B, '24C08'),      # Micro Machines Military
    (0x444e4c44, 0x165E, '24C16'),      # Micro Machines 96
]


class Eeprom:
    def __init__(self, placa, chip):
        self.placa, self.chip = placa, chip

    @property
    def suportado(self):
        return self.placa in PLACAS

    @property
    def nome_placa(self):
        return NOMES_PLACA[self.placa]

    @property
    def tamanho(self):
        return CHIPS[self.chip][1] + 1

    def cabecalho_pat(self):
        """os 16 bytes do .PAT versao 3 (comum/patches.c, eeprom_ligar)"""
        scl, sda, out, so_impar = PLACAS[self.placa]
        bits, mascara, pagina = CHIPS[self.chip]
        return bytes([scl, sda, out, so_impar, bits, 0]) + mascara.to_bytes(2, 'big') + \
            pagina.to_bytes(2, 'big') + bytes(6)


def _faixa_sram(cab):
    """(inicio, fim) da SRAM no cabecalho; None se nao declara ou se a faixa
    e invalida (Psy-O-Blade e varios hacks tem lixo ali e salvam em SRAM)"""
    if cab[0x1B0:0x1B2] != b'RA':
        return None
    ini, fim = int.from_bytes(cab[0x1B4:0x1B8], 'big'), int.from_bytes(cab[0x1B8:0x1BC], 'big')
    if not 0x200000 <= ini <= fim < 0x400000:
        return None
    return ini, fim


def detectar(cab):
    """Eeprom do jogo pelo cabecalho, ou None se ele nao usa EEPROM"""
    produto = cab[0x180:0x18E].decode('latin-1')
    s = _faixa_sram(cab)
    for codigo, placa, chip in JOGOS:
        if codigo in produto:
            if codigo[0] == ' ' and (s is None or s[1] - s[0] > 2):
                return None                  # versao modificada para SRAM
            return Eeprom(placa, chip)
    if '00000000' in produto:
        marca = (int.from_bytes(cab[:4], 'big'), int.from_bytes(cab[0x18E:0x190], 'big'))
        for primeiro, soma, chip in CODEMASTERS_SEM_CODIGO:
            if marca == (primeiro, soma):
                return Eeprom('codemasters', chip)
    # fora da lista: o cabecalho diz EEPROM ($E8 em $1B2, ou faixa minuscula)
    if s and (cab[0x1B2] == 0xE8 or s[1] - s[0] < 2):
        return Eeprom('sega', 'X24C01')
    return None
