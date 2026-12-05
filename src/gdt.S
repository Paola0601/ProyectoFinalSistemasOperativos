#include "gdt.h"

.section .data
.balign 8
gdt:
    .quad 0
    /* Segmentos planos de 32 bits, DPL 0, con el bit accessed ya puesto. */
    .quad 0x00CF9B000000FFFF
    .quad 0x00CF93000000FFFF
    .quad 0x00CFFB000000FFFF
    .quad 0x00CFF3000000FFFF
.global gdt_user_tss
gdt_user_tss:
    .quad 0
gdt_end:
gdt_pointer:
    .word gdt_end - gdt - 1
    .long gdt

.section .text
.global gdt_init
.type gdt_init, @function
gdt_init:
    lgdt gdt_pointer
    ljmp $GDT_KERNEL_CODE, $1f
1:
    movw $GDT_KERNEL_DATA, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss
    ret
.size gdt_init, . - gdt_init

.section .note.GNU-stack, "", @progbits
