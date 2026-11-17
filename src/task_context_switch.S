/* Cambio de contexto cooperativo entre llamadas ordinarias i386. */
.section .text
.global task_context_switch
.type task_context_switch, @function
task_context_switch:
    movl 4(%esp), %eax
    movl 8(%esp), %edx

    pushl %ebp
    pushl %ebx
    pushl %esi
    pushl %edi
    movl %esp, (%eax)
    movl %edx, %esp

    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    /* La dirección de retorno viene de la pila de la tarea que se reanuda. */
    ret
.size task_context_switch, . - task_context_switch

.section .note.GNU-stack, "", @progbits
