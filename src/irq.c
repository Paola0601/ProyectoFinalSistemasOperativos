#include "irq.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "keyboard.h"
#include "scheduler.h"
#include "mouse.h"
#include "framebuffer.h"
#include "usermode.h"
#include "klog.h"

extern void (*const irq_stubs[16])(void);

void irq_init(void)
{
    pic_init();
    for (unsigned i = 0; i < 16; ++i)
        idt_set_gate(0x20 + i, irq_stubs[i]);
    keyboard_init();
    if (fb_ready()) mouse_init();
    pit_init();
    pic_enable_input_timer();
    klog_event("teclado", "PS/2 y IRQ1 activos");
    klog_event("pit", "temporizador e IRQ0 activos");
    if (mouse_available()) {
        pic_enable_mouse();
        klog_event("raton", "entrada PS/2 disponible");
    }
}

void irq_dispatch(uint32_t irq)
{
    if (pic_is_spurious(irq)) return;
    if (irq == 0) pit_on_irq();
    if (irq == 1) keyboard_on_irq();
    if (irq == 12) mouse_on_irq();
    pic_eoi(irq);
    if (irq == 0) { usermode_timer(); scheduler_on_timer(); }
}
