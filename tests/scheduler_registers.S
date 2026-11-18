/* Mantiene todos los registros generales mientras IRQ0 ejecuta otro hilo. */
.section .text
.global scheduler_preemption_registers
.type scheduler_preemption_registers, @function
scheduler_preemption_registers:
    pushl %ebp
    pushl %ebx
    pushl %esi
    pushl %edi
    movl $0x11111111, %eax
    movl $0x22222222, %ebx
    movl $0x33333333, %ecx
    movl $0x44444444, %edx
    movl $0x55555555, %esi
    movl $0x66666666, %edi
    movl $0x77777777, %ebp
    movl $1, scheduler_probe_ready
.Lwait_for_other_thread:
    cmpl $2, scheduler_probe_ready
    jne .Lwait_for_other_thread
    cmpl $0x11111111, %eax
    jne .Lregister_failed
    cmpl $0x22222222, %ebx
    jne .Lregister_failed
    cmpl $0x33333333, %ecx
    jne .Lregister_failed
    cmpl $0x44444444, %edx
    jne .Lregister_failed
    cmpl $0x55555555, %esi
    jne .Lregister_failed
    cmpl $0x66666666, %edi
    jne .Lregister_failed
    cmpl $0x77777777, %ebp
    jne .Lregister_failed
    movl $1, %eax
    jmp .Lregister_done
.Lregister_failed:
    xorl %eax, %eax
.Lregister_done:
    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    ret
.size scheduler_preemption_registers, . - scheduler_preemption_registers

.section .note.GNU-stack, "", @progbits
