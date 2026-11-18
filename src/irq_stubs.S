#include "gdt.h"
.section .text
.macro IRQ number
irq_\number:
    pushl $\number
    jmp irq_common
.endm
.irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
IRQ \n
.endr

irq_common:
    pushal
    push %ds
    push %es
    push %fs
    push %gs
    movw $GDT_KERNEL_DATA, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    cld
    movl %esp, %ebx
    andl $-16, %esp
    subl $12, %esp
    /* Cuatro segmentos y ocho registros de PUSHAL preceden al numero IRQ. */
    pushl 48(%ebx)
    call irq_dispatch
    movl %ebx, %esp
    pop %gs
    pop %fs
    pop %es
    pop %ds
    popal
    addl $4, %esp
    iret

.section .rodata
.balign 4
.global irq_stubs
irq_stubs:
.macro IRQ_POINTER number
    .long irq_\number
.endm
.irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
IRQ_POINTER \n
.endr
.section .note.GNU-stack, "", @progbits
