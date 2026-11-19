/* Layout del kernel para el enlazador. */

ENTRY(_start)

SECTIONS
{
    . = 1M;

    .multiboot2 : {
        KEEP(*(.multiboot2))
    }

    .text : {
        *(.text)
        *(.text.*)
    }

    .rodata : {
        *(.rodata)
        *(.rodata.*)
    }

    .data : {
        *(.data)
        *(.data.*)
    }

    .bss : {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.note*)
        *(.comment)
        *(.eh_frame*)
    }
}

/* Fin de la imagen del kernel en memoria. */
PROVIDE(__kernel_end = .);
