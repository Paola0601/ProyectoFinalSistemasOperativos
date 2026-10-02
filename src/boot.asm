BITS 32

; Cabecera Multiboot: permite que GRUB reconozca el kernel.
section .multiboot
align 4
    dd 0x1BADB002
    dd 0x00000003
    dd -(0x1BADB002 + 0x00000003)

; Reservamos 16 KiB para la pila.
section .bss
align 16
stack_bottom:
    resb 16384
stack_top:

; Punto de entrada del kernel.
section .text
global _start
extern kernel_main

_start:
    cli
    cld
    mov esp, stack_top
    xor ebp, ebp
    call kernel_main

; Si kernel_main termina, dejamos la CPU detenida.
.detener:
    hlt
    jmp .detener

section .note.GNU-stack noalloc noexec nowrite progbits
