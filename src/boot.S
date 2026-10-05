/* Punto de entrada y configuracion inicial del kernel i386. */
.section .multiboot2, "a"
.align 8
mb2_header_start:
    .long 0xE85250D6
    .long 0
    .long mb2_header_end - mb2_header_start
    .long -(0xE85250D6 + 0 + (mb2_header_end - mb2_header_start))

    .short 0
    .short 0
    .long 8
mb2_header_end:

.section .bss
.align 16
stack_bottom:
    .skip 16384
stack_top:

.section .text
.global _start
.type _start, @function
_start:
    cli

    movl $stack_top, %esp
    movl $0, %ebp

    pushl %ebx
    pushl %eax

    call kmain

.hang:
    hlt
    jmp .hang

.size _start, . - _start

.section .note.GNU-stack, "", @progbits
