#include "gdt.h"

.section .bss
.balign 4
kernel_stack: .long 0
kernel_pages: .long 0

.section .text
.global user_enter
.type user_enter,@function
/* int user_enter(entry, stack, directory, mode), con IF apagado. */
user_enter:
    pushl %ebp
    pushl %ebx
    pushl %esi
    pushl %edi
    movl %esp, kernel_stack
    movl %cr3, %ecx
    movl %ecx, kernel_pages
    movl 28(%esp), %ecx
    movl %ecx, %cr3
    movl 20(%esp), %ecx
    movl 24(%esp), %edx
    movl 32(%esp), %eax
    pushl $GDT_USER_DATA
    pushl %edx
    pushl $0x202
    pushl $GDT_USER_CODE
    pushl %ecx
    movw $GDT_USER_DATA, %dx
    movw %dx, %ds
    movw %dx, %es
    movw %dx, %fs
    movw %dx, %gs
    iret
.size user_enter, . - user_enter

.global user_return
.type user_return,@function
/* Abandona el marco de excepción/llamada y restaura la llamada original. */
user_return:
    cli
    movl 4(%esp), %eax
    movl kernel_pages, %ecx
    movl %ecx, %cr3
    movl kernel_stack, %esp
    movw $GDT_KERNEL_DATA, %dx
    movw %dx, %ds
    movw %dx, %es
    movw %dx, %fs
    movw %dx, %gs
    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    ret
.size user_return, . - user_return
.section .note.GNU-stack, "", @progbits
