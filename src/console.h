#ifndef MINIOS_CONSOLE_H
#define MINIOS_CONSOLE_H

#include "types.h"
#include "vga.h"

/* Inicializar VGA y serie antes de usar. No es segura desde IRQ concurrentes. */
/* Redirige la salida mientras un comando breve se ejecuta en el escritorio. */
void console_capture(void (*put)(void*, char), void (*clear)(void*), void* context);
void console_putc(char c);
void console_write(const char* text);
void console_line(const char* text);
void console_backspace(void);
void console_clear(void);
void console_color(enum vga_color fg, enum vga_color bg);
void console_hex(uint32_t value);

#endif
