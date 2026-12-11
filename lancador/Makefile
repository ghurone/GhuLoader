# Lancador do Mega Drive 2017 (Tectoy, RedKid 2500).
# Gera build/MDI.BIN, que vai em TECTOY/SYS no cartao.
# Precisa do SGDK so pelas ferramentas de 68000 (gcc, as, ld, objcopy).

SGDK    ?= C:/sgdk211
BIN     := $(SGDK)/bin
CC      := $(BIN)/gcc
AS      := $(BIN)/as
LD      := $(BIN)/ld
OBJCOPY := $(BIN)/objcopy

COMUM   := ../comum
vpath %.c $(COMUM)
vpath %.s $(COMUM)

CFLAGS  := -B$(BIN)/ -m68000 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin \
           -nostdlib -fno-delete-null-pointer-checks -fno-tree-loop-distribute-patterns \
           -Wall -Wextra -Wno-unused-parameter -I$(COMUM) -I. -MMD -MP
ASFLAGS := -m68000 --register-prefix-optional -I. -I$(COMUM)

ASM     := crt0.s salto.s residente.s
FONTES  := md.c rk2500.c util.c sd.c fat.c jogo.c save.c patches.c fonte8x8.c \
           main.c tela.c texto.c capa.c opcoes.c vigia.c cheats.c bandeiras.c fita_dados.c
OBJS    := $(addprefix build/,$(ASM:.s=.o) $(FONTES:.c=.o))

all: build/MDI.BIN

# 124 KB fixos: o bilhete do Reset fica logo depois (comum/jogo.h)
build/MDI.BIN: build/lancador.elf
	$(OBJCOPY) -O binary --pad-to=0x1F000 --gap-fill=0xFF $< $@

build/lancador.elf: $(OBJS) $(COMUM)/md.ld
	$(LD) --no-warn-rwx-segments -T $(COMUM)/md.ld -Map=build/lancador.map -o $@ $(OBJS) $(SGDK)/lib/libgcc.a

build/%.o: %.c | build
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: %.s | build
	$(AS) $(ASFLAGS) -o $@ $<

build/crt0.o: cabecalho.inc
build/residente.o: $(COMUM)/linha_a.s

build:
	mkdir -p build

clean:
	rm -rf build

.PHONY: all clean

-include $(OBJS:.o=.d)
