#include "exceptions.h"

.section .text
.macro ISR_0 vector
isr_\vector:
    /* Completa el marco con un cero cuando la CPU no apila un error. */
    pushl $0
    pushl $\vector
    jmp exception_common
.endm

.macro ISR_1 vector
isr_\vector:
    pushl $\vector
    jmp exception_common
.endm

#define EXCEPTION(vector, has_error, label) ISR_ ## has_error vector
#include "exception_vectors.def"
#undef EXCEPTION

.type exception_common, @function
exception_common:
    pushal
    cld

    /* EBX conserva el marco durante la llamada C. */
    movl %esp, %ebx
    andl $-16, %esp
    subl $12, %esp
    pushl %ebx
    call exception_dispatch

    movl %ebx, %esp
    popal
    addl $INTERRUPT_FRAME_SOFTWARE_BYTES, %esp
    iret
.size exception_common, . - exception_common

.section .rodata
.balign 4
.global exception_stubs
.type exception_stubs, @object
exception_stubs:
#define EXCEPTION(vector, has_error, label) .long isr_ ## vector
#include "exception_vectors.def"
#undef EXCEPTION
.size exception_stubs, . - exception_stubs

.section .note.GNU-stack, "", @progbits
