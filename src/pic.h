#ifndef MINIOS_PIC_H
#define MINIOS_PIC_H

#include "types.h"
void pic_init(void);
void pic_enable_input_timer(void);
#ifdef MINIOS_GUI
void pic_enable_mouse(void);
#endif
int pic_is_spurious(uint32_t irq);
void pic_eoi(uint32_t irq);

#endif
