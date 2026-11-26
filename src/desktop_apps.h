#ifndef MINIOS_DESKTOP_APPS_H
#define MINIOS_DESKTOP_APPS_H
#include "framebuffer.h"
#include "ramfs.h"
#define APP_WIDTH 188
#define APP_HEIGHT 136

enum app_kind { APP_PENDING, APP_EDITOR, APP_BRICK, APP_SNAKE };
struct desktop_app {
    enum app_kind kind;
    const char *title;
    int dirty;
    union {
        struct {
            const char *name;
            char text[RAMFS_DATA_MAX];
            size_t size;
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
void app_init(struct desktop_app *app, enum app_kind kind, const char *title);
void app_key(struct desktop_app *app, int key);
void app_tick(struct desktop_app *app, uint32_t ticks);
void app_draw(struct desktop_app *app, struct surface s);
#endif
