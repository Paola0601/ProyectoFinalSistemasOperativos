#include "pic.h"
#include "io.h"

void pic_init(void)
{
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

void pic_enable_input_timer(void)
{
    outb(0x21, 0xFC);
}

#ifdef MINIOS_GUI
void pic_enable_mouse(void)
{
    /* IRQ2 enlaza el PIC secundario; IRQ12 recibe el raton. */
    outb(0x21, inb(0x21) & ~0x04);
    outb(0xA1, inb(0xA1) & ~0x10);
}

#endif

int pic_is_spurious(uint32_t irq)
{
    if (irq == 7) {
        outb(0x20, 0x0B);
        return !(inb(0x20) & 0x80);
    }
    if (irq == 15) {
        outb(0xA0, 0x0B);
        if (!(inb(0xA0) & 0x80)) {
            outb(0x20, 0x20);
            return 1;
        }
    }
    return 0;
}

void pic_eoi(uint32_t irq)
{
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
}
