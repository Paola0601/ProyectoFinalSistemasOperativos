#include "idt.h"
#include "exceptions.h"
#include "gdt.h"

struct idt_gate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t attributes;
    uint16_t offset_high;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

_Static_assert(sizeof(struct idt_gate) == 8, "Tamaño de una puerta IDT i386");
_Static_assert(sizeof(struct idt_pointer) == 6, "Tamaño del operando de LIDT");

static struct idt_gate idt[256] __attribute__((aligned(8)));
extern void (*const exception_stubs[X86_EXCEPTION_COUNT])(void);

void idt_set_gate(unsigned vector, void (*handler)(void))
{
    uint32_t address = (uint32_t)handler;
    idt[vector] = (struct idt_gate){
        .offset_low = (uint16_t)address,
        .selector = GDT_KERNEL_CODE,
        .attributes = 0x8E,
        .offset_high = (uint16_t)(address >> 16),
    };
}

void idt_set_user_gate(unsigned vector, void (*handler)(void))
{
    idt_set_gate(vector, handler);
    idt[vector].attributes |= 0x60;
}

void idt_init(void)
{
    for (size_t i = 0; i < X86_EXCEPTION_COUNT; i++) {
        idt_set_gate(i, exception_stubs[i]);
    }

    const struct idt_pointer pointer = { sizeof(idt) - 1, (uint32_t)idt };
    __asm__ volatile ("lidt %0" : : "m"(pointer) : "memory");
}
