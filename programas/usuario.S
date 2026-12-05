.section .text
.global _start
_start:
    cmpl $1, %eax
    je fallo
    cmpl $2, %eax
    je espera
    /* write(direccion, longitud) y exit(codigo) de miniOS. */
    movl $1, %eax
    movl $mensaje, %ebx
    movl $mensaje_fin - mensaje, %ecx
    int $0x80
    cmpl $mensaje_fin - mensaje, %eax
    jne error
    movl $7, %ebx
    jmp salir
error:
    movl $1, %ebx
salir:
    movl $2, %eax
    int $0x80
    ud2
fallo:
    xorl %eax, %eax
    movl (%eax), %eax
    ud2
espera:
    pause
    jmp espera
mensaje:
    .ascii "Hola desde ELF32 en modo usuario\n"
mensaje_fin:
.section .note.GNU-stack, "", @progbits
