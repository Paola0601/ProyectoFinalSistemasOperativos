#include "console.h"
#include "serial.h"

void console_putc(char c)
{
    vga_putc(c);
    serial_putc(c);
}

void console_write(const char* s)
{
    vga_write(s);
    serial_write(s);
}

void console_line(const char* s)
{
    console_write(s);
    console_putc('\n');
}

void console_backspace(void)
{
    vga_backspace();
    serial_write("\b \b");
}

void console_clear(void)
{
    vga_clear();
    serial_write("\x1B[2J\x1B[H");
}

void console_color(enum vga_color fg, enum vga_color bg)
{
    vga_set_color(fg, bg);
}

void console_hex(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    char buf[11];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 8; i++) {
        buf[2 + i] = digits[(value >> ((7 - i) * 4)) & 0xF];
    }
    buf[10] = '\0';
    console_write(buf);
}

