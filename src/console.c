#include "console.h"
#include "serial.h"

static void (*capture_put)(void*, char);
static void (*capture_clear)(void*);
static void* capture_context;

void console_capture(void (*put)(void*, char), void (*clear)(void*), void* context)
{
    capture_put = put;
    capture_clear = clear;
    capture_context = context;
}

void console_putc(char c)
{
    if (capture_put) { capture_put(capture_context, c); return; }
    vga_putc(c);
    serial_putc(c);
}

void console_write(const char* s)
{
    if (capture_put) {
        while (*s) capture_put(capture_context, *s++);
        return;
    }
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
    if (capture_put) { capture_put(capture_context, '\b'); return; }
    vga_backspace();
    serial_write("\b \b");
}

void console_clear(void)
{
    if (capture_clear) { capture_clear(capture_context); return; }
    vga_clear();
    serial_write("\x1B[2J\x1B[H");
}

void console_color(enum vga_color fg, enum vga_color bg)
{
    if (!capture_put) vga_set_color(fg, bg);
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

