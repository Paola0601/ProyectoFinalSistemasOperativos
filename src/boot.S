/* Punto de entrada y configuracion inicial del kernel i386. */
.section .multiboot2, "a"
.align 8
mb2_header_start:
    .long 0xE85250D6
    .long 0
    .long mb2_header_end - mb2_header_start
    .long -(0xE85250D6 + 0 + (mb2_header_end - mb2_header_start))

    /* Solicitud opcional de framebuffer RGB (Multiboot2 tag 5). */
    .short 5
    .short 1
    .long 20
    .long 640
    .long 480
    .long 32
    .balign 8
    .short 0
    .short 0
    .long 8
mb2_header_end:

.section .bss
.align 16
stack_bottom:
#ifdef MINIOS_DOOM
    .skip 65536
#else
    .skip 16384
#endif
stack_top:

.section .text
.global _start
.type _start, @function
_start:
    cli
    cld

    movl $stack_top, %esp
    movl $0, %ebp

    /* Alinear ESP a 16 bytes tras apilar los argumentos. */
    subl $8, %esp
    pushl %ebx
    pushl %eax

    call kmain

.hang:
    hlt
    jmp .hang

.size _start, . - _start

.section .note.GNU-stack, "", @progbits
