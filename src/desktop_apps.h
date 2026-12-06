#ifndef MINIOS_DESKTOP_APPS_H
#define MINIOS_DESKTOP_APPS_H
#include "framebuffer.h"
#include "system_ui.h"
#include "ramfs.h"
#include "desktop_tools.h"
#define APP_WIDTH 188
#define APP_HEIGHT 136

enum app_kind { APP_PENDING, APP_EDITOR, APP_BRICK, APP_SNAKE, APP_FLAP, APP_FILES, APP_TERM, APP_MONITOR, APP_SETTINGS, APP_WEB };
struct desktop_app {
    enum app_kind kind;
    const char *title;
    int dirty;
    union {
        struct desktop_browser browser;
        struct { int player_y, speed, obstacle_x, gap_y; unsigned hops; } flap;
        struct desktop_terminal terminal;
        struct settings_panel settings;
        int monitor_offset;
        struct {
            const char *name;
            char text[RAMFS_DATA_MAX + 1];
            struct text_edit edit;
            const char *status;
        } editor;
        struct {
            int x, y, dx, dy, paddle;
            unsigned bricks;
        } brick;
        struct {
            uint8_t x[36], y[36];
            int dx, dy, food_x, food_y;
            unsigned count, random;
        } snake;
    };
};
int app_store_editor(struct desktop_app* app);
void app_init(struct desktop_app *app, enum app_kind kind, const char *title);
void app_key(struct desktop_app *app, int key);
void app_tick(struct desktop_app *app, uint32_t ticks);
void app_draw(struct desktop_app *app, struct surface s);
#endif
