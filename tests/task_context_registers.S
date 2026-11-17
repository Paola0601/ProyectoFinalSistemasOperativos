/* Comprueba todos los registros preservados por una llamada i386. */
.section .text
.global task_context_check_registers
.type task_context_check_registers, @function
task_context_check_registers:
    pushl %ebp
    pushl %ebx
    pushl %esi
    pushl %edi
    subl $12, %esp  /* Alinear ESP a 16 bytes antes de llamar. */

    /* Cada hilo usa valores distintos para detectar registros intercambiados. */
    movl 32(%esp), %ebx
    leal 1(%ebx), %esi
    leal 2(%ebx), %edi
    leal 3(%ebx), %ebp
    call task_context_yield_for_test

    testb %al, %al
    jz .Lfailed
    movl 32(%esp), %ecx
    cmpl %ecx, %ebx
    jne .Lfailed
    incl %ecx
    cmpl %ecx, %esi
    jne .Lfailed
    incl %ecx
    cmpl %ecx, %edi
    jne .Lfailed
    incl %ecx
    cmpl %ecx, %ebp
    jne .Lfailed
    movl $1, %eax
    jmp .Ldone

.Lfailed:
    xorl %eax, %eax
.Ldone:
    addl $12, %esp
    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    ret
.size task_context_check_registers, . - task_context_check_registers

.section .note.GNU-stack, "", @progbits
