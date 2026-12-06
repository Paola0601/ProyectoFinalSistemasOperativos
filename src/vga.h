// Interfaz de texto VGA.

#ifndef MINIOS_VGA_H
#define MINIOS_VGA_H

#include "types.h"

enum vga_color {
    VGA_BLACK = 0,
    VGA_BLUE,
    VGA_GREEN,
    VGA_CYAN,
    VGA_RED,
    VGA_MAGENTA,
    VGA_BROWN,
    VGA_LIGHT_GREY,
    VGA_DARK_GREY,
    VGA_LIGHT_BLUE,
    VGA_LIGHT_GREEN,
    VGA_LIGHT_CYAN,
    VGA_LIGHT_RED,
    VGA_LIGHT_MAGENTA,
    VGA_YELLOW,
    VGA_WHITE
};

void vga_redraw(void);
/* Avanza por la salida anterior. Un valor positivo retrocede. */
void vga_history_move(int rows);
void vga_history_top(void);
int vga_history_viewing(void);
void vga_history_live(void);
void vga_init(void);
void vga_clear(void);
void vga_putc(char c);
void vga_backspace(void);
void vga_edit_caret(int back);
void vga_write(const char* str);
void vga_set_color(enum vga_color fg, enum vga_color bg);
void vga_write_color(const char* str, enum vga_color fg, enum vga_color bg);

#endif
