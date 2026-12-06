// Driver minimo de pantalla en modo texto VGA.

#include "vga.h"
#include "io.h"
#include "framebuffer.h"

#define VGA_WIDTH   80
#define VGA_HEIGHT  25
#define VGA_HARDWARE ((volatile uint16_t*)0xB8000)
#define HISTORY_LINES 128u
static uint16_t console_cells[VGA_WIDTH * VGA_HEIGHT];
static uint16_t history[HISTORY_LINES][VGA_WIDTH];
static size_t history_next, history_count, view_offset;
static size_t vga_row, vga_col;
static int edit_back = -1;
static uint8_t vga_color;

static void vga_update_cursor(void);

void vga_redraw(void)
{
    int rgb = fb_ready();
    if (rgb) surface_fill(fb_canvas(), 0, 0, FB_WIDTH, FB_HEIGHT, 0x101419);
    size_t first = history_count - view_offset;
    for (size_t row = 0; row < VGA_HEIGHT; row++) {
        size_t line = first + row;
        const uint16_t* cells;
        if (line < history_count)
            cells = history[(history_next + HISTORY_LINES - history_count + line) % HISTORY_LINES];
        else cells = console_cells + (line - history_count) * VGA_WIDTH;
        for (size_t col = 0; col < VGA_WIDTH; col++) {
            if (rgb) fb_terminal_cell(row, col, cells[col]);
            else VGA_HARDWARE[row * VGA_WIDTH + col] = cells[col];
        }
    }
    if (rgb) fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
    vga_update_cursor();
}

void vga_history_move(int rows)
{
    int next = (int)view_offset + rows;
    if (next < 0) next = 0;
    if (next > (int)history_count) next = (int)history_count;
    if (view_offset == (size_t)next) return;
    view_offset = (size_t)next;
    vga_redraw();
}

void vga_history_top(void)
{
    vga_history_move((int)history_count);
}

int vga_history_viewing(void)
{
    return view_offset != 0;
}

void vga_history_live(void)
{
    if (!view_offset) return;
    view_offset = 0;
    vga_redraw();
}

static void redraw_cell(size_t row, size_t col)
{
    if (view_offset) return;
    size_t index = row * VGA_WIDTH + col;
    if (fb_ready()) {
        fb_terminal_cell(row, col, console_cells[index]);
        fb_present(col * 8, row * 19, 8, 19);
    } else VGA_HARDWARE[index] = console_cells[index];
}

static inline uint16_t vga_entry(unsigned char c, uint8_t color)
{
    return (uint16_t)c | ((uint16_t)color << 8);
}

static inline uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg)
{
    return (uint8_t)(fg | (bg << 4));
}

// Registros CRTC del cursor: 0x3D4/0x3D5.
static void vga_update_cursor(void)
{
    size_t pos = vga_row * VGA_WIDTH + vga_col;
    if (edit_back >= 0 && (size_t)edit_back <= pos) pos -= edit_back;
    if (fb_ready()) {
        if (view_offset || edit_back < 0) return;
        int x = pos % VGA_WIDTH * 8, y = pos / VGA_WIDTH * 19 + 16;
        surface_fill(fb_canvas(), x, y, 7, 2, 0x90e8ef);
        fb_present(x, y, 7, 2);
        return;
    }
    if (view_offset) pos = VGA_HEIGHT * VGA_WIDTH;
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

static void vga_scroll(void)
{
    for (size_t x = 0; x < VGA_WIDTH; x++) history[history_next][x] = console_cells[x];
    history_next = (history_next + 1) % HISTORY_LINES;
    if (history_count < HISTORY_LINES) history_count++;
    if (view_offset && view_offset < history_count) view_offset++;
    for (size_t y = 1; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            console_cells[(y - 1) * VGA_WIDTH + x] = console_cells[y * VGA_WIDTH + x];
        }
    }
    for (size_t x = 0; x < VGA_WIDTH; x++) {
        console_cells[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = vga_entry(' ', vga_color);
    }
    vga_redraw();
}

void vga_clear(void)
{
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            console_cells[y * VGA_WIDTH + x] = vga_entry(' ', vga_color);
        }
    }
    vga_row = vga_col = 0;
    history_count = history_next = view_offset = 0;
    vga_redraw();
}

void vga_init(void)
{
    vga_color = vga_entry_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_clear();
}

void vga_set_color(enum vga_color fg, enum vga_color bg)
{
    vga_color = vga_entry_color(fg, bg);
}

void vga_putc(char c)
{
    if (c == '\n') {
        vga_col = 0;
        if (++vga_row == VGA_HEIGHT) {
            vga_row = VGA_HEIGHT - 1;
            vga_scroll();
        }
        vga_update_cursor();
        return;
    }
    if (c == '\r') {
        vga_col = 0;
        vga_update_cursor();
        return;
    }

    console_cells[vga_row * VGA_WIDTH + vga_col] = vga_entry((unsigned char)c, vga_color);

    redraw_cell(vga_row, vga_col);
    if (++vga_col == VGA_WIDTH) {
        vga_col = 0;
        if (++vga_row == VGA_HEIGHT) {
            vga_row = VGA_HEIGHT - 1;
            vga_scroll();
        }
    }
    vga_update_cursor();
}

void vga_backspace(void)
{
    if (vga_col > 0) {
        vga_col--;
    } else if (vga_row > 0) {
        vga_row--;
        vga_col = VGA_WIDTH - 1;
    } else {
        return;
    }
    console_cells[vga_row * VGA_WIDTH + vga_col] = vga_entry(' ', vga_color);
    redraw_cell(vga_row, vga_col);
    vga_update_cursor();
}

void vga_write(const char* str)
{
    for (size_t i = 0; str[i] != '\0'; i++) {
        vga_putc(str[i]);
    }
}

void vga_write_color(const char* str, enum vga_color fg, enum vga_color bg)
{
    uint8_t saved = vga_color;
    vga_set_color(fg, bg);
    vga_write(str);
    vga_color = saved;
}

void vga_edit_caret(int back)
{
    size_t end = vga_row * VGA_WIDTH + vga_col;
    if (fb_ready() && edit_back >= 0 && (size_t)edit_back <= end) {
        size_t previous = end - edit_back;
        redraw_cell(previous / VGA_WIDTH, previous % VGA_WIDTH);
    }
    edit_back = back;
    vga_update_cursor();
}
