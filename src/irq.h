#ifndef MINIOS_IRQ_H
#define MINIOS_IRQ_H

#include "types.h"

/* Preserva IF, incluso en secciones criticas anidadas. */
static inline uint32_t irq_save(void)
{
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags)
{
    __asm__ volatile ("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

/* Inicializar con IF=0. El llamador habilita IF al terminar el arranque. */
void irq_init(void);
void irq_dispatch(uint32_t irq);

#endif
