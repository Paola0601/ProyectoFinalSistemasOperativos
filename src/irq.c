#include "irq.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "keyboard.h"
#include "scheduler.h"
#ifdef MINIOS_GUI
#include "mouse.h"
#include "framebuffer.h"
#endif

extern void (*const irq_stubs[16])(void);

void irq_init(void)
{
    pic_init();
    for (unsigned i = 0; i < 16; ++i)
        idt_set_gate(0x20 + i, irq_stubs[i]);
    keyboard_init();
#ifdef MINIOS_GUI
    if (fb_ready()) mouse_init();
#endif
    pit_init();
    pic_enable_input_timer();
#ifdef MINIOS_GUI
    if (mouse_available()) pic_enable_mouse();
#endif
}

void irq_dispatch(uint32_t irq)
{
    if (pic_is_spurious(irq)) return;
    if (irq == 0) pit_on_irq();
    if (irq == 1) keyboard_on_irq();
#ifdef MINIOS_GUI
    if (irq == 12) mouse_on_irq();
#endif
    pic_eoi(irq);
    if (irq == 0) scheduler_on_timer();
}
