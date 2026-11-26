// Driver minimo de pantalla en modo texto VGA.

#include "vga.h"
#include "io.h"
#ifdef MINIOS_GUI
#include "framebuffer.h"
#endif

#define VGA_WIDTH   80
#define VGA_HEIGHT  25
#define VGA_HARDWARE ((volatile uint16_t*)0xB8000)
#ifdef MINIOS_GUI
static uint16_t console_cells[VGA_WIDTH * VGA_HEIGHT];
#define VGA_MEMORY (fb_ready() ? console_cells : VGA_HARDWARE)
void vga_redraw(void)
{
    if (!fb_ready()) return;
    surface_fill(fb_canvas(), 0, 0, FB_WIDTH, FB_HEIGHT, 0x101419);
    for (int row = 0; row < VGA_HEIGHT; row++)
        for (int col = 0; col < VGA_WIDTH; col++)
            fb_terminal_cell(row, col, console_cells[row * VGA_WIDTH + col]);
    fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
}
static void redraw_cell(size_t row, size_t col)
{
    if (!fb_ready()) return;
    fb_terminal_cell(row, col, console_cells[row * VGA_WIDTH + col]);
    fb_present(col * 8, row * 19, 8, 19);
}
#else
#define VGA_MEMORY VGA_HARDWARE
#endif

static size_t  vga_row;
static size_t  vga_col;
static uint8_t vga_color;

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
#ifdef MINIOS_GUI
    if (fb_ready()) return;
#endif
    uint16_t pos = (uint16_t)(vga_row * VGA_WIDTH + vga_col);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

static void vga_scroll(void)
{
    for (size_t y = 1; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[(y - 1) * VGA_WIDTH + x] = VGA_MEMORY[y * VGA_WIDTH + x];
        }
    }
    for (size_t x = 0; x < VGA_WIDTH; x++) {
        VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = vga_entry(' ', vga_color);
    }
#ifdef MINIOS_GUI
    vga_redraw();
#endif
}

void vga_clear(void)
{
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        for (size_t x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry(' ', vga_color);
        }
    }
#ifdef MINIOS_GUI
    vga_redraw();
#endif
    vga_row = 0;
    vga_col = 0;
    vga_update_cursor();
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
            vga_scroll();
            vga_row = VGA_HEIGHT - 1;
        }
        vga_update_cursor();
        return;
    }
    if (c == '\r') {
        vga_col = 0;
        vga_update_cursor();
        return;
    }

    VGA_MEMORY[vga_row * VGA_WIDTH + vga_col] = vga_entry((unsigned char)c, vga_color);

#ifdef MINIOS_GUI
    redraw_cell(vga_row, vga_col);
#endif
    if (++vga_col == VGA_WIDTH) {
        vga_col = 0;
        if (++vga_row == VGA_HEIGHT) {
            vga_scroll();
            vga_row = VGA_HEIGHT - 1;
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
    VGA_MEMORY[vga_row * VGA_WIDTH + vga_col] = vga_entry(' ', vga_color);
#ifdef MINIOS_GUI
    redraw_cell(vga_row, vga_col);
#endif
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
