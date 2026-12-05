#ifndef MINIOS_IDT_H
#define MINIOS_IDT_H

void idt_init(void);
/* Instalar puertas con IF=0. */
void idt_set_gate(unsigned vector, void (*handler)(void));
void idt_set_user_gate(unsigned vector, void (*handler)(void));

#endif
