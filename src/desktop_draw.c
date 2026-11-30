#include "framebuffer.h"

void surface_fill(struct surface s, int x, int y, int w, int h, uint32_t color)
{
    int right = x + w < s.width ? x + w : s.width;
    int bottom = y + h < s.height ? y + h : s.height;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    for (int row = y; row < bottom; row++)
        for (int col = x; col < right; col++)
            s.pixels[row * s.stride + col] = color;
}

void surface_disc(struct surface s, int x, int y, int radius, uint32_t color)
{
    for (int dy = -radius; dy <= radius; dy++) {
        int row = y + dy;
        if (row < 0 || row >= s.height) continue;
        for (int dx = -radius; dx <= radius; dx++) {
            int col = x + dx;
            if (col >= 0 && col < s.width && dx * dx + dy * dy <= radius * radius)
                s.pixels[row * s.stride + col] = color;
        }
    }
}

void surface_blit(struct surface dst, int x, int y, struct surface src)
{
    for (int row = 0; row < src.height; row++) {
        int dy = row + y;
        if (dy < 0 || dy >= dst.height) continue;
        for (int col = 0; col < src.width; col++) {
            int dx = col + x;
            if (dx >= 0 && dx < dst.width)
                dst.pixels[dy * dst.stride + dx] = src.pixels[row * src.stride + col];
        }
    }
}

void surface_blit_scaled(struct surface dst, int x, int y, struct surface src, int scale)
{
    if (scale <= 1) { surface_blit(dst, x, y, src); return; }
    /* El compositor centra el contenido y asegura que entra en la vista. */
    for (int row = 0; row < src.height; row++) {
        const uint32_t* from = src.pixels + row * src.stride;
        for (int line = 0; line < scale; line++) {
            int dy = y + row * scale + line;
            if (dy < 0 || dy >= dst.height) continue;
            uint32_t* to = dst.pixels + dy * dst.stride;
            for (int col = 0; col < src.width; col++)
                for (int pixel = 0; pixel < scale; pixel++) {
                    int dx = x + col * scale + pixel;
                    if (dx >= 0 && dx < dst.width) to[dx] = from[col];
                }
        }
    }
}

/* Fuente propia de 5x7. Cada mascara indica las columnas de una fila. */
static const uint8_t letters[96][7] = {
    ['A'-32]={14,17,17,31,17,17,17}, ['B'-32]={30,17,17,30,17,17,30},
    ['C'-32]={14,17,16,16,16,17,14}, ['D'-32]={30,17,17,17,17,17,30},
    ['E'-32]={31,16,16,30,16,16,31}, ['F'-32]={31,16,16,30,16,16,16},
    ['G'-32]={14,17,16,23,17,17,15}, ['H'-32]={17,17,17,31,17,17,17},
    ['I'-32]={14,4,4,4,4,4,14}, ['J'-32]={7,2,2,2,18,18,12},
    ['K'-32]={17,18,20,24,20,18,17}, ['L'-32]={16,16,16,16,16,16,31},
    ['M'-32]={17,27,21,21,17,17,17}, ['N'-32]={17,25,21,19,17,17,17},
    ['O'-32]={14,17,17,17,17,17,14}, ['P'-32]={30,17,17,30,16,16,16},
    ['Q'-32]={14,17,17,17,21,18,13}, ['R'-32]={30,17,17,30,20,18,17},
    ['S'-32]={15,16,16,14,1,1,30}, ['T'-32]={31,4,4,4,4,4,4},
    ['U'-32]={17,17,17,17,17,17,14}, ['V'-32]={17,17,17,17,17,10,4},
    ['W'-32]={17,17,17,21,21,27,17}, ['X'-32]={17,17,10,4,10,17,17},
    ['Y'-32]={17,17,10,4,4,4,4}, ['Z'-32]={31,1,2,4,8,16,31},
    ['a'-32]={0,0,14,1,15,17,15}, ['b'-32]={16,16,30,17,17,17,30},
    ['c'-32]={0,0,14,16,16,17,14}, ['d'-32]={1,1,15,17,17,17,15},
    ['e'-32]={0,0,14,17,31,16,14}, ['f'-32]={6,9,8,30,8,8,8},
    ['g'-32]={0,0,15,17,15,1,14}, ['h'-32]={16,16,30,17,17,17,17},
    ['i'-32]={4,0,12,4,4,4,14}, ['j'-32]={2,0,6,2,2,18,12},
    ['k'-32]={16,16,18,20,24,20,18}, ['l'-32]={12,4,4,4,4,4,14},
    ['m'-32]={0,0,26,21,21,17,17}, ['n'-32]={0,0,30,17,17,17,17},
    ['o'-32]={0,0,14,17,17,17,14}, ['p'-32]={0,0,30,17,30,16,16},
    ['q'-32]={0,0,15,17,15,1,1}, ['r'-32]={0,0,22,25,16,16,16},
    ['s'-32]={0,0,15,16,14,1,30}, ['t'-32]={8,8,30,8,8,9,6},
    ['u'-32]={0,0,17,17,17,19,13}, ['v'-32]={0,0,17,17,17,10,4},
    ['w'-32]={0,0,17,17,21,21,10}, ['x'-32]={0,0,17,10,4,10,17},
    ['y'-32]={0,0,17,17,15,1,14}, ['z'-32]={0,0,31,2,4,8,31},
    ['0'-32]={14,17,19,21,25,17,14}, ['1'-32]={4,12,4,4,4,4,14},
    ['2'-32]={14,17,1,2,4,8,31}, ['3'-32]={30,1,1,14,1,1,30},
    ['4'-32]={2,6,10,18,31,2,2}, ['5'-32]={31,16,16,30,1,1,30},
    ['6'-32]={14,16,16,30,17,17,14}, ['7'-32]={31,1,2,4,8,8,8},
    ['8'-32]={14,17,17,14,17,17,14}, ['9'-32]={14,17,17,15,1,1,14},
    ['!'-32]={4,4,4,4,4,0,4}, ['"'-32]={10,10,10,0,0,0,0},
    ['#'-32]={10,10,31,10,31,10,10}, ['$'-32]={4,15,20,14,5,30,4},
    ['%'-32]={24,25,2,4,8,19,3}, ['&'-32]={12,18,20,8,21,18,13},
    [39-32]={4,4,8,0,0,0,0}, ['('-32]={2,4,8,8,8,4,2},
    [')'-32]={8,4,2,2,2,4,8}, ['*'-32]={0,21,14,31,14,21,0},
    ['+'-32]={0,4,4,31,4,4,0}, [','-32]={0,0,0,0,4,4,8},
    ['.'-32]={0,0,0,0,0,0,4}, [':'-32]={0,0,4,0,4,0,0},
    [';'-32]={0,0,4,0,4,4,8}, ['-'-32]={0,0,0,31,0,0,0},
    ['_'-32]={0,0,0,0,0,0,31}, ['/'-32]={1,2,2,4,8,8,16},
    ['<'-32]={2,4,8,16,8,4,2}, ['='-32]={0,0,31,0,31,0,0},
    ['>'-32]={8,4,2,1,2,4,8}, ['?'-32]={14,17,1,2,4,0,4},
    ['@'-32]={14,17,23,21,23,16,14}, ['['-32]={14,8,8,8,8,8,14},
    [92-32]={16,8,8,4,2,2,1}, [']'-32]={14,2,2,2,2,2,14},
    ['^'-32]={4,10,17,0,0,0,0}, [96-32]={8,4,0,0,0,0,0},
    ['{'-32]={2,4,4,8,4,4,2}, ['|'-32]={4,4,4,4,4,4,4},
    ['}'-32]={8,4,4,2,4,4,8}, ['~'-32]={0,0,0,9,22,0,0}
};

void surface_text(struct surface s, int x, int y, const char *text, int scale, uint32_t color)
{
    for (; *text; text++, x += 6 * scale) {
        unsigned c = (unsigned char)*text;
        if (c < 32 || c > 126) c = '?';
        const uint8_t *glyph = letters[c - 32];
        for (int dy = 0; dy < 7; dy++)
            for (int dx = 0; dx < 5; dx++)
                if (glyph[dy] & (16 >> dx))
                    surface_fill(s, x + dx * scale, y + dy * scale, scale, scale, color);
    }
}
