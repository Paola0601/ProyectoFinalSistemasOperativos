OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)

PHDRS { codigo PT_LOAD FLAGS(5); }
SECTIONS {
    . = 0x40000000;
    .text : { *(.text*) *(.rodata*) } :codigo
    /DISCARD/ : { *(.note*) *(.comment) }
}
