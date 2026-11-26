#include "desktop.h"
#include "desktop_apps.h"
#include "console.h"
#include "keyboard.h"
#include "mouse.h"
#include "pit.h"
#include "serial.h"
#include "string.h"
#include "version.h"

#define WHITE 0xf5f4e7
#define TASKBAR 449
#define TITLE_H 16
#define BORDER 2
#define WIN_W (APP_WIDTH + 2 * BORDER)
#define WIN_H (APP_HEIGHT + TITLE_H + BORDER)
#define MAX_WINDOWS 3

struct window {
    struct desktop_app app;
    int x, y;
    int used;
};
struct launcher {
    const char *label, *title;
    enum app_kind kind;
    int x, y, file;
};
static const struct launcher icons[] = {
    {"DOOM", "DOOM", APP_PENDING, 35, 23, 0},
    {"WTEXT", "FILE.TXT", APP_EDITOR, 85, 23, 0},
    {"BRICK", "BRICK", APP_BRICK, 135, 23, 0},
    {"SNAKE", "SNAKE", APP_SNAKE, 185, 23, 0},
    {"FLAP", "FLAP", APP_PENDING, 235, 23, 0},
    {"FILE2.TXT", "FILE2.TXT", APP_EDITOR, 41, 66, 1},
    {"FILE.TXT", "FILE.TXT", APP_EDITOR, 97, 66, 1}
};

static struct window windows[MAX_WINDOWS];
static uint32_t surfaces[MAX_WINDOWS][APP_WIDTH * APP_HEIGHT];
static int order[MAX_WINDOWS], count, moving;
static int grab_x, grab_y;
static const char *status;

static int in_rect(int x, int y, int left, int top, int width, int height)
{
    return x >= left && y >= top && x < left + width && y < top + height;
}

static int clamp(int value, int min, int max)
{
    if (value < min) return min;
    return value > max ? max : value;
}

static void mountain(struct surface s, int peak_x, int peak_y, int left, int right, int color)
{
    const int bottom = 371;
    int height = bottom - peak_y;
    for (int row = 0; row < height; row++) {
        int x0 = peak_x + (left - peak_x) * row / height;
        int x1 = peak_x + (right - peak_x) * row / height;
        surface_fill(s, x0, peak_y + row, x1 - x0 + 1, 1, color);
    }
}

static void draw_background(struct surface s)
{
    surface_fill(s, 0, 0, FB_WIDTH, FB_HEIGHT, 0x10151b);
    for (int y = 12; y < TASKBAR; y++) {
        unsigned tone = (y / 5) / 2;
        uint32_t color = ((31 - tone / 4) << 16) |
                         ((105 - tone / 2) << 8) | (116 - tone / 2);
        surface_fill(s, 12, y, 616, 1, color);
    }
    /* Ilustracion pixelada original: planeta anillado y silueta de los Andes. */
    surface_disc(s, 320, 248, 101, 0x2f8290);
    surface_disc(s, 320, 248, 84, 0x5195a1);
    surface_disc(s, 320, 242, 67, 0xe0b37d);
    surface_disc(s, 310, 234, 64, 0xebc991);
    surface_disc(s, 293, 219, 12, 0xcf9b71);
    surface_disc(s, 339, 256, 19, 0xd4a276);
    for (int dx = -120; dx <= 120; dx++) {
        int y = 277 - dx / 4 + dx * dx / 430;
        surface_fill(s, 320 + dx, y, 1, 4, 0x93d2c2);
        surface_fill(s, 320 + dx, y + 5, 1, 2, 0x77b2b2);
    }
    static const int stars[][2] = {{187,187},{440,160},{454,238},{193,247},
        {359,150},{247,164},{473,286},{224,202},{413,207},{183,300}};
    for (unsigned i = 0; i < sizeof(stars)/sizeof(stars[0]); i++) {
        surface_fill(s, stars[i][0] - 2, stars[i][1], 5, 1, 0xb9ddd0);
        surface_fill(s, stars[i][0], stars[i][1] - 2, 1, 5, 0xb9ddd0);
    }
    mountain(s, 342, 272, 201, 497, 0x284652);
    mountain(s, 342, 272, 294, 380, 0x56777a);
    mountain(s, 280, 298, 163, 408, 0x233a46);
    mountain(s, 280, 298, 245, 306, 0x45636b);
    mountain(s, 380, 316, 271, 471, 0x1d3945);
    surface_fill(s, 184, 371, 272, 2, 0x3c8590);
    surface_fill(s, 230, 379, 172, 2, 0x418b95);
    surface_fill(s, 279, 388, 93, 2, 0x3c8590);
}

static void draw_icon(struct surface s, const struct launcher *icon)
{
    int x = icon->x, y = icon->y;
    surface_fill(s, x - 9, y, 18, 18, 0x29343a);
    surface_fill(s, x - 9, y, 18, 1, 0x4b6570);
    if (icon->file) {
        for (int line = 0; line < 4; line++)
            surface_fill(s, x - 5, y + 4 + line * 3, 10, 1, 0xd9e0d9);
    } else {
        for (int dx = 0; dx < 8; dx++)
            surface_fill(s, x - 3 + dx, y + 9 - (7 - dx) / 2, 1, 8 - dx, 0xdfeceb);
    }
    if (icon->kind == APP_PENDING) surface_fill(s, x + 6, y + 14, 3, 3, 0xe7ba71);
    int label_x = x - (int)strlen(icon->label) * 3;
    surface_text(s, label_x + 1, y + 23, icon->label, 1, 0x12303a);
    surface_text(s, label_x, y + 22, icon->label, 1, WHITE);
}

static void draw_window(struct surface s, int slot, int focused)
{
    struct window *w = &windows[slot];
    struct surface content = {surfaces[slot], APP_WIDTH, APP_HEIGHT};
    surface_fill(s, w->x + 3, w->y + 4, WIN_W, WIN_H, 0x16333b);
    surface_fill(s, w->x, w->y, WIN_W, WIN_H, 0x161a20);
    surface_fill(s, w->x, w->y, WIN_W, TITLE_H, focused ? 0x1745b8 : 0x525d65);
    surface_text(s, w->x + 6, w->y + 4, w->app.title, 1, WHITE);
    if (w->app.dirty) surface_text(s, w->x + 76, w->y + 4, "*", 1, WHITE);
    surface_fill(s, w->x + WIN_W - 14, w->y + 3, 11, 10, 0x263342);
    surface_text(s, w->x + WIN_W - 11, w->y + 5, "X", 1, WHITE);
    app_draw(&w->app, content);
    surface_blit(s, w->x + BORDER, w->y + TITLE_H, content);
}

static void draw_cursor(struct surface s, struct mouse_state mouse)
{
    for (int row = 0; row < 12; row++) {
        int width = row < 8 ? row + 1 : 3;
        surface_fill(s, mouse.x, mouse.y + row, width, 1, 0x111820);
        if (width > 2) surface_fill(s, mouse.x + 1, mouse.y + row, width - 2, 1, WHITE);
    }
}

static void draw(struct mouse_state mouse)
{
    struct surface s = fb_canvas();
    draw_background(s);
    for (unsigned i = 0; i < sizeof(icons)/sizeof(icons[0]); i++) draw_icon(s, &icons[i]);
    for (int i = 0; i < count; i++) draw_window(s, order[i], i == count - 1);
    surface_fill(s, 12, TASKBAR, 616, 22, 0x22272f);
    surface_fill(s, 12, TASKBAR, 616, 1, 0x41545b);
    surface_fill(s, 14, TASKBAR + 2, 74, 18, 0x343e47);
    surface_text(s, 20, TASKBAR + 8, "> TERMINAL", 1, WHITE);
    const char version[] = "miniOS " MINIOS_VERSION;
    surface_text(s, 622 - ((int)sizeof(version) - 1) * 6, TASKBAR + 8, version, 1, WHITE);
    if (status) surface_text(s, 101, TASKBAR + 8, status, 1, 0xe7ba71);
    if (mouse_available() && !mouse_is_absolute()) draw_cursor(s, mouse);
    fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
}

static void raise_window(int position)
{
    int item = order[position];
    for (int i = position; i < count - 1; i++) order[i] = order[i + 1];
    order[count - 1] = item;
}

static void open_icon(const struct launcher *icon)
{
    if (icon->kind == APP_PENDING) {
        status = icon->x == 35 ? "DOOM pendiente" : "FLAP pendiente";
        return;
    }
    for (int i = 0; i < count; i++) {
        if (!strcmp(windows[order[i]].app.title, icon->title)) {
            raise_window(i);
            return;
        }
    }
    if (count == MAX_WINDOWS) {
        status = "Cierra una ventana para abrir otra";
        return;
    }
    int slot = 0;
    while (windows[slot].used) slot++;
    struct window *w = &windows[slot];
    w->used = 1;
    if (icon->kind == APP_BRICK) { w->x = 111; w->y = 182; }
    else if (icon->kind == APP_SNAKE) { w->x = 365; w->y = 100; }
    else { w->x = 216 + count * 17; w->y = 172 + count * 18; }
    app_init(&w->app, icon->kind, icon->title);
    order[count++] = slot;
}

static int click(int x, int y)
{
    status = 0;
    if (in_rect(x, y, 12, TASKBAR, 76, 22)) return 0;
    for (int i = count - 1; i >= 0; i--) {
        int slot = order[i];
        struct window *w = &windows[slot];
        if (!in_rect(x, y, w->x, w->y, WIN_W, WIN_H)) continue;
        raise_window(i);
        if (in_rect(x, y, w->x + WIN_W - 16, w->y, 16, TITLE_H)) {
            if (w->app.dirty) status = "Borrador descartado";
            w->used = 0;
            count--;
        } else if (y < w->y + TITLE_H) {
            moving = slot;
            grab_x = x - w->x;
            grab_y = y - w->y;
        }
        return 1;
    }
    for (unsigned i = 0; i < sizeof(icons)/sizeof(icons[0]); i++)
        if (in_rect(x, y, icons[i].x - 25, icons[i].y, 51, 33)) {
            open_icon(&icons[i]);
            break;
        }
    return 1;
}

static void seed_files(void)
{
    static int seeded;
    if (seeded) return;
    seeded = 1;
    static const char first[] = "Bienvenida al miniOS!\nEdita este archivo.\n";
    static const char second[] = "Archivos virtuales en RAM.\nCtrl+S para guardar.\n";
    if (ramfs_create("FILE.TXT") == RAMFS_OK) ramfs_write("FILE.TXT", first, sizeof(first) - 1);
    if (ramfs_create("FILE2.TXT") == RAMFS_OK) ramfs_write("FILE2.TXT", second, sizeof(second) - 1);
}

void desktop_command(const char *args)
{
    if (*args) { console_line("Uso: desktop"); return; }
    if (!fb_ready()) { console_line("Modo texto activo. Reinicia y elige miniOS en GRUB para abrir el escritorio."); return; }
    mouse_prefer_absolute();
    seed_files();
    memset(windows, 0, sizeof(windows));
    count = 0;
    moving = -1;
    status = mouse_available() ? "Esc vuelve a la shell" : "Raton no detectado. Esc vuelve.";
    keyboard_desktop_mode(1);
    struct mouse_state mouse = mouse_sample();
    unsigned seen_click = mouse.left_presses;
    uint32_t frame = 0, last = pit_ticks();
    draw(mouse);
    serial_write("[desktop] activo\n");
    for (;;) {
        /* El PIT mantiene vivas las aplicaciones incluso sin entrada. */
        __asm__ volatile ("hlt");
        uint32_t now = pit_ticks();
        if ((uint32_t)(now - last) < 4) continue;
        last = now;
        mouse = mouse_sample();
        if (mouse.left_presses != seen_click) {
            seen_click = mouse.left_presses;
            moving = -1;
            if (!click(mouse.click_x, mouse.click_y)) break;
        }
        if (moving >= 0) {
            struct window *w = &windows[moving];
            int held = mouse.buttons & 1;
            int x = held ? mouse.x : mouse.release_x;
            int y = held ? mouse.y : mouse.release_y;
            w->x = clamp(x - grab_x, 12, 628 - WIN_W);
            w->y = clamp(y - grab_y, 12, TASKBAR - WIN_H);
            if (!held) moving = -1;
        }
        int key;
        unsigned keys = 0;
        while (keys++ < 48 && (key = keyboard_try_getchar()) >= 0) {
            if (key == 27) goto back;
            if (key == '\t' && count > 1) raise_window(0);
            else if (count) app_key(&windows[order[count - 1]].app, key);
        }
        frame++;
        for (int i = 0; i < count; i++) app_tick(&windows[order[i]].app, frame);
        draw(mouse);
    }
back:
    keyboard_desktop_mode(0);
    vga_redraw();
    console_line("[desktop] de vuelta en la consola.");
}
