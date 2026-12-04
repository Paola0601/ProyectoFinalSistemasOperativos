#ifndef MINIOS_FRAMEBUFFER_H
#define MINIOS_FRAMEBUFFER_H
#include "types.h"

#define FB_WIDTH 640
#define FB_HEIGHT 480
struct surface {
    uint32_t *pixels;
    int width, height, stride;
};
int fb_init(uint32_t mbi);
int fb_ready(void);
unsigned fb_width(void);
unsigned fb_height(void);
struct surface fb_canvas(void);
void fb_present(int x, int y, int width, int height);
void surface_fill(struct surface s, int x, int y, int w, int h, uint32_t color);
void surface_disc(struct surface s, int x, int y, int radius, uint32_t color);
void surface_text(struct surface s, int x, int y, const char *text, int scale, uint32_t color);
void surface_blit(struct surface dst, int x, int y, struct surface src);
void surface_blit_scaled(struct surface dst, int x, int y, struct surface src, int scale);
void fb_terminal_cell(int row, int col, uint16_t entry);
#endif
