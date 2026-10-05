// Acceso a puertos de E/S x86.

#ifndef MINIOS_IO_H
#define MINIOS_IO_H

#include "types.h"

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t result;
    __asm__ volatile ("inb %1, %0" : "=a"(result) : "Nd"(port));
    return result;
}

static inline void io_wait(void)
{
    outb(0x80, 0);
}

#endif
