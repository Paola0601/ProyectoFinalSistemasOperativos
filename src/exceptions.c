#include "exceptions.h"
#include "console.h"
#include "usermode.h"

static const struct {
    const char* name;
    int has_error;
} exception_info[X86_EXCEPTION_COUNT] = {
#define EXCEPTION(vector, has_error, label) [vector] = { label, has_error },
#include "exception_vectors.def"
#undef EXCEPTION
};

void exception_dispatch(struct interrupt_frame* frame)
{
    if ((frame->cs & 3u) == 3u && usermode_dispatch(frame)) return;
    uint32_t vector = frame->vector;
    if (vector >= X86_EXCEPTION_COUNT) {
        console_line("Vector inesperado en el kernel");
        for (;;) __asm__ volatile ("hlt");
    }
    uint32_t fault_address = 0;
    if (vector == 14) {
        __asm__ volatile ("movl %%cr2, %0" : "=r"(fault_address));
    }

    console_write("EXCEPTION vector=");
    console_hex(vector);
    console_putc(' ');
    console_write(exception_info[vector].name);
    console_write(" EIP=");
    console_hex(frame->eip);
    if (exception_info[vector].has_error) {
        console_write(" error=");
        console_hex(frame->error_code);
    }
    if (vector == 14) {
        console_write(" CR2=");
        console_hex(fault_address);
    }
    console_putc('\n');

    if (vector == 3) {
        return;
    }

    console_line("KERNEL HALTED");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
