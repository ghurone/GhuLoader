/* md.ld - Mega Drive / RedKid 2500 sem SGDK */
OUTPUT_FORMAT("elf32-m68k")
OUTPUT_ARCH(m68k)
ENTRY(_start)

MEMORY
{
    rom (rx)  : ORIGIN = 0x000000, LENGTH = 0x400000
    /* $FF7000-$FF7FFF fica livre para a copia de salto.s ($FF70C4, como a
       Tectoy); a pilha desce de $FFFE00 */
    ram (rwx) : ORIGIN = 0xFF0000, LENGTH = 0x7000
    ram_alta (rw) : ORIGIN = 0xFF8000, LENGTH = 0x7000
}

SECTIONS
{
    .text : {
        KEEP(*(.vetores))
        KEEP(*(.cabecalho))
        *(.text.inicio)
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(2);
    } > rom

    .data : {
        _data_inicio = .;
        /* NA_RAM (tipos.h) */
        . = ALIGN(2);
        _ram_codigo_inicio = .;
        *(.ram_codigo .ram_codigo.*)
        . = ALIGN(2);
        _ram_codigo_fim = .;
        *(.data .data.*)
        . = ALIGN(2);
        _data_fim = .;
    } > ram AT > rom
    _data_carga = LOADADDR(.data);

    .bss (NOLOAD) : {
        _bss_inicio = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(2);
        _bss_fim = .;
    } > ram

    .ram_alta (NOLOAD) : {
        *(.ram_alta .ram_alta.*)
    } > ram_alta

    _rom_fim = LOADADDR(.data) + SIZEOF(.data);
    _pilha_topo = 0x00FFFE00;

    /DISCARD/ : { *(.comment) *(.note*) }
}

/* no Reset o firmware recarrega o MDI.BIN inteiro; o bilhete do Reset fica
   logo depois, em $1FE00 (jogo.h) */
ASSERT(_rom_fim <= 0x1F000, "o programa passou de 124 KB")
