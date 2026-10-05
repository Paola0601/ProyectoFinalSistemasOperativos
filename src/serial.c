// Driver minimo del puerto serie COM1.

#include "serial.h"
#include "io.h"

#define COM1 0x3F8

void serial_init(void)
{
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);   /* DLAB habilitado. */
    outb(COM1 + 0, 0x03);   /* Divisor = 3 -> 38400 bps. */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8 bits, sin paridad, 1 stop bit. */
    outb(COM1 + 2, 0xC7);   /* FIFO habilitado; umbral de 14 bytes. */
    outb(COM1 + 4, 0x0B);   /* DTR, RTS y OUT2. */
}

static int serial_tx_ready(void)
{
    return inb(COM1 + 5) & 0x20;
}

void serial_putc(char c)
{
    while (!serial_tx_ready()) {
    }
    outb(COM1, (uint8_t)c);
}

void serial_write(const char* str)
{
    for (size_t i = 0; str[i] != '\0'; i++) {
        serial_putc(str[i]);
    }
}
