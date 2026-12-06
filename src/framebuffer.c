#include "framebuffer.h"
#include "paging.h"

#define VIDEO_VIRTUAL 0xE0000000u
#define VIDEO_LIMIT (16u * 1024u * 1024u)
struct mb2_framebuffer {
    uint32_t type, size;
    uint64_t address;
    uint32_t pitch, width, height;
    uint8_t bpp, mode;
    uint16_t reserved;
    uint8_t r_pos, r_size, g_pos, g_size, b_pos, b_size;
} __attribute__((packed));

static uint32_t pixels[FB_WIDTH * FB_HEIGHT];
static struct mb2_framebuffer fb;
static volatile uint8_t *video;
static uint16_t source_x[2048], source_y[1536];

static int valid_rgb(const struct mb2_framebuffer *tag)
{
    if (tag->mode != 1 || (tag->bpp != 24 && tag->bpp != 32) ||
        tag->r_size != 8 || tag->g_size != 8 || tag->b_size != 8 ||
        tag->r_pos > tag->bpp - 8 || tag->g_pos > tag->bpp - 8 ||
        tag->b_pos > tag->bpp - 8) return 0;
    uint32_t red = 255u << tag->r_pos, green = 255u << tag->g_pos;
    uint32_t blue = 255u << tag->b_pos;
    return !(red & green) && !(red & blue) && !(green & blue);
}

static const struct mb2_framebuffer *find_framebuffer(uint32_t mbi)
{
    /* GRUB data must fit the boot identity map, including the tag headers. */
    if (mbi < 4096 || mbi > 0x3ffffff8u) return 0;
    uint32_t total = *(const uint32_t *)mbi;
    if (total < 16 || total > 0x40000000u - mbi) return 0;
    for (uint32_t off = 8; off <= total - 8;) {
        const uint32_t *tag = (const uint32_t *)(mbi + off);
        if (!tag[0] || tag[1] < 8 || tag[1] > total - off) break;
        if (tag[0] == 8 && tag[1] >= sizeof(struct mb2_framebuffer))
            return (const struct mb2_framebuffer *)tag;
        off += (tag[1] + 7) & ~7u;
    }
    return 0;
}

int fb_init(uint32_t mbi)
{
    const struct mb2_framebuffer *tag = find_framebuffer(mbi);
    if (!tag || !valid_rgb(tag) || tag->address < 4096 ||
        tag->width < 320 || tag->height < 240 ||
        tag->width > 2048 || tag->height > 1536 ||
        tag->pitch < tag->width * (tag->bpp / 8) ||
        tag->pitch > VIDEO_LIMIT / tag->height) return 0;

    uint32_t bytes = tag->pitch * tag->height;
    if (tag->address + bytes > 0x100000000ull) return 0;
    uint32_t base = (uint32_t)tag->address & ~4095u;
    uint32_t offset = (uint32_t)tag->address & 4095u;

    uint32_t done = 0;
    while (done < offset + bytes) {
        if (!paging_map(VIDEO_VIRTUAL + done, base + done, PAGING_WRITE)) {
            while (done) {
                done -= 4096;
                paging_unmap(VIDEO_VIRTUAL + done);
            }
            return 0;
        }
        done += 4096;
    }
    fb = *tag;
    for (unsigned x = 0; x < fb.width; x++) source_x[x] = x * FB_WIDTH / fb.width;
    for (unsigned y = 0; y < fb.height; y++) source_y[y] = y * FB_HEIGHT / fb.height;
    video = (volatile uint8_t *)(VIDEO_VIRTUAL + offset);
    return 1;
}

int fb_ready(void) { return video != 0; }
unsigned fb_width(void) { return fb.width; }
unsigned fb_height(void) { return fb.height; }
struct surface fb_canvas(void) { return (struct surface){pixels, FB_WIDTH, FB_HEIGHT, FB_WIDTH}; }

void fb_present(int x, int y, int width, int height)
{
    if (!video) return;
    /* Escalado a la resolucion real, respetando el pitch de cada fila. */
    unsigned left, top, right, bottom;
    if (fb.width == FB_WIDTH && fb.height == FB_HEIGHT) {
        left = x;
        top = y;
        right = x + width;
        bottom = y + height;
    } else {
        left = (x * fb.width + FB_WIDTH - 1) / FB_WIDTH;
        top = (y * fb.height + FB_HEIGHT - 1) / FB_HEIGHT;
        right = ((x + width) * fb.width + FB_WIDTH - 1) / FB_WIDTH;
        bottom = ((y + height) * fb.height + FB_HEIGHT - 1) / FB_HEIGHT;
    }

    unsigned bytes = fb.bpp / 8;
    int direct = bytes == 4 && fb.r_pos == 16 && fb.g_pos == 8 && fb.b_pos == 0 &&
        !(fb.pitch & 3) && !(fb.address & 3);
    for (unsigned row = top; row < bottom; row++) {
        const uint32_t *src = pixels + source_y[row] * FB_WIDTH;
        volatile uint8_t *dst = video + row * fb.pitch + left * bytes;
        if (direct) {
            volatile uint32_t *out = (volatile uint32_t *)dst;
            for (unsigned col = left; col < right; col++) *out++ = src[source_x[col]];
            continue;
        }
        for (unsigned col = left; col < right; col++) {
            uint32_t rgb = src[source_x[col]];
            uint32_t pixel = ((rgb >> 16) << fb.r_pos) |
                (((rgb >> 8) & 255) << fb.g_pos) | ((rgb & 255) << fb.b_pos);
            for (unsigned n = 0; n < bytes; n++) *dst++ = (uint8_t)(pixel >> (8 * n));
        }
    }
}

void fb_terminal_cell(int row, int col, uint16_t entry)
{
    static const uint32_t palette[] = {
        0x101419,0x203ea0,0x258450,0x26838a,0x9f3836,0x7b5198,0xa97642,0xcbd4d7,
        0x596464,0x6594ff,0x8de497,0x90e8ef,0xff8888,0xe69aff,0xf0dc83,0xffffff
    };
    int x = col * 8, y = row * 19;
    struct surface s = fb_canvas();
    surface_fill(s, x, y, 8, 19, palette[entry >> 12]);
    char letter[] = {(char)entry, 0};
    uint32_t glyph[35] = {0};
    struct surface mask = {glyph, 5, 7, 5};
    surface_text(mask, 0, 0, letter, 1, 1);
    uint32_t ink = palette[(entry >> 8) & 15u];
    for (int gy = 0; gy < 7; ++gy)
        for (int gx = 0; gx < 5; ++gx)
            if (glyph[gy * 5 + gx]) surface_fill(s, x + 1 + gx, y + 2 + gy * 2, 1, 2, ink);
}
