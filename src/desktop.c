#include "desktop.h"
#include "desktop_apps.h"
#include "web_view.h"
#include "ramfs_disk.h"
#include "process.h"
#include "console.h"
#include "keyboard.h"
#include "mouse.h"
#include "minios_doom.h"
#include "pit.h"
#include "serial.h"
#include "string.h"
#include "session.h"

#define WHITE 0xf5f4e7
#define TASKBAR 449
#define TITLE_H 16
#define BORDER 2
#define WIN_W (APP_WIDTH + 2 * BORDER)
#define WIN_H (APP_HEIGHT + TITLE_H + BORDER)
#define MAX_WINDOWS 3
#define DESKTOP_EDGE 12
#define TASK_FIRST 204
#define TASK_WIDTH 94

struct window {
    struct desktop_app app;
    char title[RAMFS_NAME_MAX + 1];
    uint32_t frames, pid;
    int x, y;
    int used, minimized, maximized, pending_key;
};
struct rect { int x, y, width, height; };
struct launcher {
    const char *label, *title;
    enum app_kind kind;
    int x, y, file;
};
static const struct launcher icons[] = {
    {"DOOM", "DOOM", APP_PENDING, 35, 23, 0},
    {"Bloc de notas", "FILE.TXT", APP_EDITOR, 85, 23, 0},
    {"BRICK", "BRICK", APP_BRICK, 135, 23, 0},
    {"SNAKE", "SNAKE", APP_SNAKE, 185, 23, 0},
    {"FLAP", "FLAP", APP_FLAP, 235, 23, 0},
    {"Archivos", "Archivos", APP_FILES, 285, 23, 1},
    {"TERM", "Terminal", APP_TERM, 335, 23, 0},
    {"MONITOR", "Procesos", APP_MONITOR, 385, 23, 0},
    {"TERM2", "Terminal 2", APP_TERM, 435, 23, 0},
    {"NAVEGADOR", "Navegador", APP_WEB, 510, 23, 0},
    {"FILE2.TXT", "FILE2.TXT", APP_EDITOR, 41, 66, 1},
    {"FILE.TXT", "FILE.TXT", APP_EDITOR, 97, 66, 1},
    {"Comandos", "COMANDOS.TXT", APP_EDITOR, 155, 66, 1}
};

static struct window windows[MAX_WINDOWS];
static uint32_t surfaces[MAX_WINDOWS][APP_WIDTH * APP_HEIGHT];
static int order[MAX_WINDOWS], count, moving, scrolling, selecting, fullscreen;
static int grab_x, grab_y;
static const char *status;
static int desktop_active;

static const char* game_name(enum app_kind kind)
{
    if (kind == APP_BRICK) return "brick";
    if (kind == APP_SNAKE) return "snake";
    if (kind == APP_FLAP) return "flap";
    return 0;
}

static enum app_kind game_kind(const char* name)
{
    if (!strcmp(name, "brick")) return APP_BRICK;
    if (!strcmp(name, "snake")) return APP_SNAKE;
    if (!strcmp(name, "flap")) return APP_FLAP;
    return APP_PENDING;
}

int desktop_game_name(const char* name)
{
    return game_kind(name) != APP_PENDING;
}

static const char* client_name(enum app_kind kind)
{
    if (kind == APP_FILES) return "archivos";
    if (kind == APP_WEB) return "navegador";
    if (kind == APP_EDITOR) return "bloc";
    return 0;
}

static void window_turn(void* context)
{
    struct window* w = context;
    if (w->app.kind == APP_WEB) web_step();
    else if (w->app.kind == APP_FILES) {
        struct desktop_browser* browser = &w->app.browser;
        int files = browser_count(browser);
        if (browser->selected >= files) browser->selected = files ? files - 1 : 0;
    } else if (w->app.kind == APP_EDITOR) app_key(&w->app, w->pending_key);
    else app_tick(&w->app, ++w->frames);
}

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
    if (session.high_contrast) {
        surface_fill(s, DESKTOP_EDGE, DESKTOP_EDGE, FB_WIDTH - 2 * DESKTOP_EDGE,
                     TASKBAR - DESKTOP_EDGE, 0x08262c);
        return;
    }
    const struct desktop_theme* theme = system_theme();
    for (unsigned y = 12; y < TASKBAR; y++) {
        uint32_t color = 0;
        for (unsigned shift = 0; shift <= 16; shift += 8) {
            unsigned top = theme->horizon >> shift & 255, bottom = theme->footer >> shift & 255;
            color |= ((top * (TASKBAR - y) + bottom * (y - 12)) / (TASKBAR - 12)) << shift;
        }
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
    static const char* const symbols[] = {
        [APP_PENDING]="D", [APP_BRICK]="B", [APP_SNAKE]="S", [APP_FLAP]="F",
        [APP_TERM]=">", [APP_MONITOR]="M", [APP_WEB]="W", [APP_EDITOR]="T", [APP_FILES]="A"
    };
    static const uint32_t colors[] = {
        [APP_PENDING]=0xef8479, [APP_BRICK]=0xb5a5ff, [APP_SNAKE]=0x9be3a6,
        [APP_FLAP]=0xffcb77, [APP_TERM]=0xa3f0da, [APP_MONITOR]=0xa5d6ff,
        [APP_WEB]=0x83dfea, [APP_EDITOR]=0xffbbda, [APP_FILES]=0xffd697
    };
    if (icon->file && icon->kind == APP_EDITOR) {
        for (int line = 0; line < 4; ++line)
            surface_fill(s, x - 5, y + 4 + line * 3, 10, 1, 0xd9e0d9);
    } else if (symbols[icon->kind]) {
        surface_text(s, x - 5, y + 2, symbols[icon->kind], 2, colors[icon->kind]);
    }
    if (icon->kind == APP_PENDING && !minios_doom_available()) surface_fill(s, x + 6, y + 14, 3, 3, 0xe7ba71);
    if (icon->kind == APP_EDITOR && !icon->file) {
        surface_text(s, x - 21, y + 22, "Bloc de", 1, WHITE);
        surface_text(s, x - 15, y + 31, "notas", 1, WHITE);
        return;
    }
    int label_x = x - (int)strlen(icon->label) * 3;
    surface_text(s, label_x + 1, y + 23, icon->label, 1, 0x12303a);
    surface_text(s, label_x, y + 22, icon->label, 1, WHITE);
}

static int focused_position(void)
{
    for (int i = count - 1; i >= 0; i--)
        if (!windows[order[i]].minimized) return i;
    return -1;
}

static int window_width(const struct window* w)
{
    return w->app.kind == APP_WEB ? WEB_WINDOW_WIDTH : WIN_W;
}

static int window_height(const struct window* w)
{
    return w->app.kind == APP_WEB ? WEB_WINDOW_HEIGHT : WIN_H;
}

static struct rect window_rect(int slot)
{
    struct window* w = &windows[slot];
    if (fullscreen == slot) return (struct rect){0, 0, FB_WIDTH, FB_HEIGHT};
    if (w->maximized)
        return (struct rect){DESKTOP_EDGE, DESKTOP_EDGE, FB_WIDTH - DESKTOP_EDGE * 2,
                             TASKBAR - DESKTOP_EDGE};
    return (struct rect){w->x, w->y, window_width(w), window_height(w)};
}

static struct rect content_rect(int slot, struct rect area)
{
    if (fullscreen == slot) return area;
    return (struct rect){area.x + BORDER, area.y + TITLE_H,
                         area.width - 2 * BORDER, area.height - TITLE_H - BORDER};
}

static struct surface view(struct surface canvas, struct rect area)
{
    return (struct surface){canvas.pixels + area.y * canvas.stride + area.x,
                            area.width, area.height, canvas.stride};
}

static void draw_title(struct surface s, const struct window* w, struct rect area, int focused)
{
    int right = area.x + area.width;
    surface_fill(s, area.x, area.y, area.width, TITLE_H, focused ? system_theme()->focus : 0x525d65);
    struct rect name = {area.x + 6, area.y, area.width - 58, TITLE_H};
    surface_text(view(s, name), 0, 4, w->app.title, 1, WHITE);
    if (w->app.kind == APP_TERM)
        surface_text(s, right - 59, area.y + 4, "+", 1, WHITE);
    if (w->app.dirty) surface_text(s, right - 56, area.y + 4, "*", 1, WHITE);
    surface_fill(s, right - 46, area.y + 3, 12, 10, 0x263342);
    surface_text(s, right - 43, area.y + 5, "-", 1, WHITE);
    surface_fill(s, right - 30, area.y + 3, 12, 10, 0x263342);
    surface_text(s, right - 27, area.y + 5, w->maximized ? "=" : "+", 1, WHITE);
    surface_fill(s, right - 14, area.y + 3, 11, 10, 0x523641);
    surface_text(s, right - 11, area.y + 5, "X", 1, WHITE);
}

static void draw_window(struct surface s, int slot, int focused)
{
    struct window *w = &windows[slot];
    struct rect area = window_rect(slot);
    struct rect body = content_rect(slot, area);
    struct surface target = view(s, body);
    if (fullscreen != slot) {
        if (!w->maximized) surface_fill(s, area.x + 3, area.y + 4, area.width, area.height, 0x16333b);
        surface_fill(s, area.x, area.y, area.width, area.height, 0x161a20);
        draw_title(s, w, area, focused);
    }
    if (w->app.kind == APP_EDITOR) {
        app_draw(&w->app, target);
        return;
    }
    if (w->app.kind == APP_FILES) {
        browser_draw(&w->app.browser, target);
        return;
    }
    if (w->app.kind == APP_TERM) {
        terminal_draw(&w->app.terminal, target);
        return;
    }
    if (w->app.kind == APP_WEB) {
        web_draw(target);
        return;
    }
    if (w->app.kind == APP_SETTINGS) {
        settings_draw(&w->app.settings, target);
        return;
    }
    if (w->app.kind == APP_MONITOR && target.width >= 400) {
        monitor_details(target, w->app.monitor_offset);
        return;
    }
    struct surface content = {surfaces[slot], APP_WIDTH, APP_HEIGHT, APP_WIDTH};
    app_draw(&w->app, content);
    if (w->app.kind == APP_MONITOR) {
        uint32_t brick = 0, snake = 0, flap = 0;
        for (int i = 0; i < count; i++) {
            struct window *open = &windows[order[i]];
            if (open->app.kind == APP_BRICK) brick += open->frames;
            if (open->app.kind == APP_SNAKE) snake += open->frames;
            if (open->app.kind == APP_FLAP) flap += open->frames;
        }
        monitor_draw(content, w->app.monitor_offset, brick, snake, flap);
    }
    if (target.width == APP_WIDTH && target.height == APP_HEIGHT) {
        surface_blit(target, 0, 0, content);
    } else {
        int scale = target.width / APP_WIDTH;
        if (scale > target.height / APP_HEIGHT) scale = target.height / APP_HEIGHT;
        surface_fill(target, 0, 0, target.width, target.height, 0x0a0e14);
        surface_blit_scaled(target, (target.width - APP_WIDTH * scale) / 2,
                            (target.height - APP_HEIGHT * scale) / 2, content, scale);
    }
}

static void draw_cursor(struct surface s, struct mouse_state mouse)
{
    for (int row = 0; row < 12; row++) {
        int width = row < 8 ? row + 1 : 3;
        surface_fill(s, mouse.x, mouse.y + row, width, 1, 0x111820);
        if (width > 2) surface_fill(s, mouse.x + 1, mouse.y + row, width - 2, 1, WHITE);
    }
}

static void draw_taskbar(struct surface s, int focus)
{
    surface_fill(s, 12, TASKBAR, 616, 23, 0x1c2531);
    surface_fill(s, 12, TASKBAR, 616, 1, 0x3d5663);
    surface_fill(s, 15, TASKBAR + 3, 73, 17, 0x323d4e);
    surface_text(s, 22, TASKBAR + 8, "> CONSOLA", 1, WHITE);
    surface_fill(s, 94, TASKBAR + 3, 48, 17, system_theme()->control);
    surface_text(s, 104, TASKBAR + 8, "TERM", 1, WHITE);
    surface_fill(s, 147, TASKBAR + 3, 51, 17, system_theme()->control);
    surface_text(s, 149, TASKBAR + 8, "ARCHIVOS", 1, WHITE);
    for (int slot = 0; slot < MAX_WINDOWS; slot++) {
        struct window* w = &windows[slot];
        if (!w->used) continue;
        int x = TASK_FIRST + slot * TASK_WIDTH;
        uint32_t color = slot == focus ? 0x255881 : w->minimized ? 0x283342 : 0x374457;
        surface_fill(s, x, TASKBAR + 3, TASK_WIDTH - 4, 17, color);
        surface_fill(s, x + 5, TASKBAR + 16, 10, 2, w->minimized ? 0x708090 : 0x75c8dd);
        struct rect label = {x + 5, TASKBAR + 5, TASK_WIDTH - (w->pid ? 34 : 14), 10};
        surface_text(view(s, label), 0, 2, w->app.title, 1, WHITE);
        if (w->pid && w->pid < 10000) {
            char digits[6];
            uint32_t pid = w->pid;
            unsigned i = sizeof(digits) - 1;
            digits[i] = 0;
            do { digits[--i] = '0' + pid % 10; pid /= 10; } while (pid);
            surface_text(s, x + TASK_WIDTH - 28, TASKBAR + 7, digits + i, 1, WHITE);
        }
    }
    surface_fill(s, 488, TASKBAR + 3, 52, 17, system_theme()->control);
    surface_text(s, 495, TASKBAR + 8, "AJUSTE", 1, WHITE);
    char clock[12], date[11];
    system_datetime(clock, date);
    surface_text(s, 622 - (int)strlen(date) * 6, TASKBAR + 2, date, 1, system_theme()->accent);
    surface_text(s, 622 - (int)strlen(clock) * 6, TASKBAR + 13, clock, 1, WHITE);
}

static void draw(struct mouse_state mouse)
{
    struct surface s = fb_canvas();
    if (fullscreen >= 0) {
        draw_window(s, fullscreen, 1);
        surface_fill(s, FB_WIDTH - 112, 4, 108, 16, system_theme()->control);
        surface_text(s, FB_WIDTH - 107, 8, "Salir pantalla", 1, WHITE);
    } else {
        int focus = focused_position();
        draw_background(s);
        for (unsigned i = 0; i < sizeof(icons)/sizeof(icons[0]); i++) draw_icon(s, &icons[i]);
        for (int i = 0; i < count; i++)
            if (!windows[order[i]].minimized) draw_window(s, order[i], i == focus);
        draw_taskbar(s, focus >= 0 ? order[focus] : -1);
        if (status) {
            surface_fill(s, 18, TASKBAR - 21, (int)strlen(status) * 6 + 12, 17, 0x222c3b);
            surface_text(s, 24, TASKBAR - 16, status, 1, 0xe7ba71);
        }
    }
    if (mouse_available() && !mouse_is_absolute()) draw_cursor(s, mouse);
    fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
}

static void raise_window(int position)
{
    int item = order[position];
    windows[item].minimized = 0;
    for (int i = position; i < count - 1; i++) order[i] = order[i + 1];
    order[count - 1] = item;
}

static void close_window(int position)
{
    int slot = order[position];
    struct window* w = &windows[slot];
    if (w->app.dirty) status = "Borrador descartado";
    if (w->pid) process_native_close(w->pid);
    if (w->app.kind == APP_TERM) process_pinky_cancel(w->app.terminal.pinky_pid);
    if (w->app.kind == APP_WEB) web_close();
    if (moving == slot) moving = -1;
    if (selecting == slot) selecting = -1;
    if (scrolling == slot) scrolling = -1;
    if (fullscreen == slot) fullscreen = -1;
    w->used = 0;
    for (int i = position; i < count - 1; i++) order[i] = order[i + 1];
    count--;
}

static void open_window_instance(enum app_kind kind, const char* title, int new_instance)
{
    int instances = 0;
    for (int i = 0; i < count; i++) {
        struct desktop_app* app = &windows[order[i]].app;
        if (app->kind == kind && !strcmp(app->title, title)) {
            if (!new_instance) {
                raise_window(i);
                return;
            }
            instances++;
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
    w->minimized = w->maximized = 0;
    w->frames = w->pid = 0;
    if (kind == APP_BRICK) { w->x = 111; w->y = 182; }
    else if (kind == APP_SNAKE) { w->x = 365; w->y = 100; }
    else if (kind == APP_FLAP) { w->x = 225; w->y = 248; }
    else if (kind == APP_SETTINGS) { w->x = 420; w->y = 26; }
    else if (kind == APP_FILES) { w->x = 28; w->y = 124; }
    else if (kind == APP_WEB) { w->x = 28; w->y = 105; }
    else if (kind == APP_MONITOR) { w->x = 426; w->y = 290; }
    else if (kind == APP_TERM) { w->x = !strcmp(title, "Terminal 2") ? 28 : 314; w->y = 290; }
    else { w->x = 216 + count * 17; w->y = 172 + count * 18; }
    if (instances) {
        w->x = clamp(w->x - 60 * instances, DESKTOP_EDGE, FB_WIDTH - DESKTOP_EDGE - WIN_W);
        w->y = clamp(w->y + 48 * instances, DESKTOP_EDGE, TASKBAR - WIN_H);
    }
    memcpy(w->title, title, strlen(title) + 1);
    app_init(&w->app, kind, w->title);
    const char* app_name = client_name(kind);
    const char* program = app_name ? app_name : game_name(kind);
    if (program) {
        w->pid = process_native_create(program, window_turn, w, app_name != 0);
        if (!w->pid) {
            w->used = 0;
            status = "Sin espacio para otro proceso";
            return;
        }
    }
    order[count++] = slot;
    if (kind == APP_EDITOR) browser_remember(title);
}

static void open_window(enum app_kind kind, const char* title)
{
    open_window_instance(kind, title, 0);
}

static void open_file(struct desktop_browser* browser, int row)
{
    struct ramfs_info info;
    if (!browser_file_at(browser, row, &info)) return;
    browser->selected = row;
    browser->clicked = 0;
    if (info.directory) {
        memcpy(browser->path, info.name, strlen(info.name) + 1);
        browser->selected = 0;
        browser->status = 0;
    } else open_window(APP_EDITOR, info.name);
}

static void window_key(struct window* w, int key)
{
    struct desktop_app* app = &w->app;
    if (app->kind == APP_TERM) terminal_key(&app->terminal, key);
    else if (app->kind == APP_WEB) web_key(key);
    else if (app->kind == APP_EDITOR) {
        w->pending_key = key;
        (void)process_native_turn(w->pid);
    }
    else if (app->kind == APP_MONITOR) {
        if (key == KEY_UP) app->monitor_offset = clamp(app->monitor_offset - 1, 0, PROCESS_SUMMARY_SLOTS - 1);
        if (key == KEY_DOWN) app->monitor_offset = clamp(app->monitor_offset + 1, 0, PROCESS_SUMMARY_SLOTS - 1);
    } else if (app->kind == APP_FILES) {
        struct desktop_browser* browser = &app->browser;
        if (key == '\n' && browser->mode == BROWSE) open_file(browser, browser->selected);
        else browser_key(browser, key);
    } else app_key(app, key);
}

static void body_click(int slot, struct rect area, int x, int y)
{
    struct desktop_app* app = &windows[slot].app;
    struct rect body = content_rect(slot, area);
    if (!in_rect(x, y, body.x, body.y, body.width, body.height)) return;
    if (app->kind == APP_TERM) {
        if (terminal_live_exit(&app->terminal, body.width, x - body.x, y - body.y)) return;
        if (terminal_scrollbar(&app->terminal, body.width, x - body.x, y - body.y)) scrolling = slot;
        else if (!app->terminal.live &&
                 terminal_select(&app->terminal, body.width, x - body.x, y - body.y, 1)) selecting = slot;
        return;
    }
    if (app->kind == APP_WEB) {
        if (web_click(body.width, x - body.x, y - body.y)) scrolling = slot;
        return;
    }
    if (app->kind == APP_SETTINGS) {
        settings_click(&app->settings, x - body.x, y - body.y);
        return;
    }
    if (app->kind != APP_FILES) return;
    int row = browser_click(&app->browser, body.width, body.height, x - body.x, y - body.y);
    if (row >= 0) {
        open_file(&app->browser, row);
        int focus = focused_position();
        if (fullscreen == slot && focus >= 0 && order[focus] != slot) fullscreen = -1;
    }
}

static int click(int x, int y)
{
    status = 0;
    if (fullscreen >= 0) {
        if (in_rect(x, y, FB_WIDTH - 112, 4, 108, 16)) fullscreen = -1;
        else body_click(fullscreen, window_rect(fullscreen), x, y);
        return 1;
    }
    if (in_rect(x, y, 12, TASKBAR, 76, 23)) return 0;
    if (in_rect(x, y, 94, TASKBAR + 3, 48, 17)) { open_window(APP_TERM, "Terminal"); return 1; }
    if (in_rect(x, y, 147, TASKBAR + 3, 51, 17)) { open_window(APP_FILES, "Archivos"); return 1; }
    if (in_rect(x, y, 488, TASKBAR + 3, 52, 17)) {
        open_window(APP_SETTINGS, "Configuracion");
        return 1;
    }
    if (y >= TASKBAR && y < TASKBAR + 23 && x >= TASK_FIRST &&
        x < TASK_FIRST + MAX_WINDOWS * TASK_WIDTH) {
        int slot = (x - TASK_FIRST) / TASK_WIDTH;
        for (int i = 0; i < count; i++) if (order[i] == slot) {
            if (i == focused_position()) windows[slot].minimized = 1;
            else raise_window(i);
            break;
        }
        return 1;
    }
    for (int i = count - 1; i >= 0; i--) {
        int slot = order[i];
        struct window *w = &windows[slot];
        struct rect area = window_rect(slot);
        if (w->minimized || !in_rect(x, y, area.x, area.y, area.width, area.height)) continue;
        raise_window(i);
        if (y < area.y + TITLE_H) {
            int from_right = area.x + area.width - x;
            if (from_right <= 16) {
                close_window(count - 1);
            } else if (from_right <= 32) {
                w->maximized = !w->maximized;
            } else if (from_right <= 48) {
                w->minimized = 1;
            } else if (from_right <= 64 && w->app.kind == APP_TERM) {
                open_window(APP_TERM, !strcmp(w->title, "Terminal") ? "Terminal 2" : "Terminal");
            } else if (!w->maximized) {
                moving = slot;
                grab_x = x - w->x;
                grab_y = y - w->y;
            }
        } else body_click(slot, area, x, y);
        return 1;
    }
    for (unsigned i = 0; i < sizeof(icons)/sizeof(icons[0]); i++)
        if (in_rect(x, y, icons[i].x - 25, icons[i].y, 51, 33)) {
            if (icons[i].kind == APP_PENDING) status = minios_doom_play();
            else open_window(icons[i].kind, icons[i].title);
            break;
        }
    return 1;
}

static void scroll_under_mouse(struct mouse_state mouse)
{
    if (!mouse.wheel) return;
    for (int i = count - 1; i >= 0; i--) {
        int slot = order[i];
        struct window* w = &windows[slot];
        if (w->minimized || (fullscreen >= 0 && fullscreen != slot)) continue;
        struct rect area = window_rect(slot);
        if (!in_rect(mouse.x, mouse.y, area.x, area.y, area.width, area.height)) continue;
        if (w->app.kind == APP_TERM) terminal_scroll(&w->app.terminal, -mouse.wheel * 3);
        if (w->app.kind == APP_WEB) web_scroll(mouse.wheel * 3);
        return;
    }
}

static void seed_files(void)
{
    static int seeded;
    if (seeded) return;
    seeded = 1;
    if (!ramfs_disk_restored()) {
        static const char first[] = "Bienvenida al miniOS!\nEdita este archivo.\n";
        static const char second[] = "Archivos virtuales en RAM.\nCtrl+S para guardar.\n";
        if (ramfs_create("FILE.TXT") == RAMFS_OK) ramfs_write("FILE.TXT", first, sizeof(first) - 1);
        if (ramfs_create("FILE2.TXT") == RAMFS_OK) ramfs_write("FILE2.TXT", second, sizeof(second) - 1);
    }
    static const char demo[] =
        "help archivos\nmkdir prueba\ncd prueba\npwd\ntouch pao.txt\n"
        "write pao.txt hola\ncat pao.txt\ncd /\n"
        "touch demo.pky\nwrite demo.pky leer a; leer b; comparar a b\n"
        "run pinky demo.pky\nTERM2:\nhtop live\n"
        "Navegador:\nhttp://10.0.2.2:8080/fips/index.html";
    _Static_assert(sizeof(demo) - 1 <= RAMFS_V1_DATA_MAX, "La nota debe caber en v1");
    if (ramfs_create("COMANDOS.TXT") == RAMFS_OK)
        ramfs_write("COMANDOS.TXT", demo, sizeof(demo) - 1);
}

static void launch_game(enum app_kind kind)
{
    const char* title = kind == APP_BRICK ? "BRICK" : kind == APP_SNAKE ? "SNAKE" : "FLAP";
    open_window_instance(kind, title, 1);
}

static void desktop_run(enum app_kind initial)
{
    if (!fb_ready()) { console_line("Modo texto activo. Reinicia y elige miniOS en GRUB para abrir el escritorio."); return; }
    mouse_prefer_absolute();
    seed_files();
    memset(windows, 0, sizeof(windows));
    web_init();
    count = 0;
    moving = scrolling = selecting = fullscreen = -1;
    status = mouse_available() ? 0 : "Raton no detectado. Esc vuelve.";
    keyboard_desktop_mode(1);
    struct mouse_state mouse = mouse_sample();
    unsigned seen_click = mouse.left_presses;
    desktop_active = 1;
    if (initial != APP_PENDING) launch_game(initial);
    uint32_t last = pit_ticks();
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
            moving = scrolling = selecting = -1;
            if (!click(mouse.click_x, mouse.click_y)) break;
        }
        scroll_under_mouse(mouse);
        if (scrolling >= 0) {
            struct rect body = content_rect(scrolling, window_rect(scrolling));
            int held = mouse.buttons & 1;
            int y = held ? mouse.y : mouse.release_y;
            if (windows[scrolling].app.kind == APP_WEB) web_drag_scroll(y - body.y);
            else terminal_drag_scroll(&windows[scrolling].app.terminal, y - body.y);
            if (!held) scrolling = -1;
        }
        if (selecting >= 0) {
            struct rect body = content_rect(selecting, window_rect(selecting));
            int held = mouse.buttons & 1;
            int x = held ? mouse.x : mouse.release_x;
            int y = held ? mouse.y : mouse.release_y;
            terminal_select(&windows[selecting].app.terminal, body.width, x - body.x, y - body.y, 0);
            if (!held) selecting = -1;
        }
        if (moving >= 0) {
            struct window *w = &windows[moving];
            int held = mouse.buttons & 1;
            int x = held ? mouse.x : mouse.release_x;
            int y = held ? mouse.y : mouse.release_y;
            w->x = clamp(x - grab_x, 12, 628 - window_width(w));
            w->y = clamp(y - grab_y, 12, TASKBAR - window_height(w));
            if (!held) moving = -1;
        }
        int key;
        unsigned keys = 0;
        while (keys++ < 48 && (key = keyboard_try_getchar()) >= 0) {
            int focus = focused_position();
            if (key == KEY_FULLSCREEN) {
                if (fullscreen >= 0) fullscreen = -1;
                else if (focus >= 0) fullscreen = order[focus];
                continue;
            }
            if (key == 27) {
                if (focus >= 0 && windows[order[focus]].app.kind == APP_TERM &&
                    windows[order[focus]].app.terminal.live) {
                    windows[order[focus]].app.terminal.live = 0;
                    continue;
                }
                struct desktop_app* focused = focus >= 0 ? &windows[order[focus]].app : 0;
                if (focused && focused->kind == APP_WEB && web_escape()) continue;
                if (focused && focused->kind == APP_FILES && focused->browser.mode != BROWSE) {
                    focused->browser.mode = BROWSE;
                    focused->browser.status = 0;
                    continue;
                }
                if (fullscreen >= 0) { fullscreen = -1; continue; }
                goto back;
            }
            if (key == '\t' && focus >= 0 && windows[order[focus]].app.kind == APP_WEB) {
                web_key(key);
                continue;
            }
            if (key == '\t' && fullscreen < 0) {
                for (int i = 0; i < focus; i++) if (!windows[order[i]].minimized) {
                    raise_window(i);
                    break;
                }
            } else if (focus >= 0) {
                int slot = order[focus];
                window_key(&windows[slot], key);
                int current = focused_position();
                if (fullscreen >= 0 && current >= 0 && order[current] != slot)
                    fullscreen = -1;
            }
        }
        for (int i = 0; i < count;) {
            struct window* w = &windows[order[i]];
            if (w->pid && !process_native_alive(w->pid)) {
                close_window(i);
                continue;
            }
            if (w->pid && w->app.kind != APP_EDITOR) (void)process_native_turn(w->pid);
            i++;
        }
        process_background_step();
        draw(mouse);
    }
back:
    web_close();
    process_background_stop();
    for (int i = 0; i < count; i++) {
        struct window* w = &windows[order[i]];
        if (w->pid) process_native_close(w->pid);
    }
    desktop_active = 0;
    keyboard_desktop_mode(0);
    vga_redraw();
    console_line("[desktop] de vuelta en la consola.");
}


void desktop_command(const char* args)
{
    if (*args) { console_line("Uso: desktop"); return; }
    desktop_run(APP_PENDING);
}

void desktop_start_game(const char* name)
{
    enum app_kind kind = game_kind(name);
    if (kind == APP_PENDING) return;
    if (desktop_active) launch_game(kind);
    else desktop_run(kind);
}


int desktop_editor_in_tree(const char* path)
{
    size_t length = strlen(path);
    for (int i = 0; i < count; ++i) {
        const struct window* w = &windows[order[i]];
        if (w->app.kind != APP_EDITOR) continue;
        if (strlen(w->title) >= length && !memcmp(w->title, path, length) &&
            (w->title[length] == 0 || w->title[length] == '/')) return 1;
    }
    return 0;
}

int desktop_move_file(const char* source, const char* destination)
{
    int result = ramfs_move(source, destination);
    if (result != RAMFS_OK || !strcmp(source, destination)) return result;
    if (ramfs_disk_available() && !ramfs_disk_sync()) {
        (void)ramfs_move(destination, source);
        return RAMFS_IO;
    }
    browser_rebase_recent(source, destination);
    if (!desktop_active) return RAMFS_OK;
    for (int i = 0; i < count; ++i) {
        struct window* w = &windows[order[i]];
        if (w->app.kind == APP_EDITOR) ramfs_rebase_path(w->title, source, destination);
        if (w->app.kind == APP_FILES) ramfs_rebase_path(w->app.browser.path, source, destination);
    }
    return RAMFS_OK;
}

int desktop_store_editors(void)
{
    if (!desktop_active) return 1;
    for (int i = 0; i < count; i++) {
        struct desktop_app* app = &windows[order[i]].app;
        if (app->kind == APP_EDITOR && app->dirty && !app_store_editor(app)) return 0;
    }
    return 1;
}
