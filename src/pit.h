#ifndef MINIOS_PIT_H
#define MINIOS_PIT_H

#include "types.h"
#define PIT_INPUT_HZ 1193182u
#define PIT_DIVISOR 11932u

void pit_init(void);
void pit_on_irq(void);
/* Contador modulo 2^32. Solo cuenta IRQ atendidas, no tiempo con IF=0. */
uint32_t pit_ticks(void);
uint32_t pit_frequency_millihz(void);
int pit_commands_init(void);

#endif
