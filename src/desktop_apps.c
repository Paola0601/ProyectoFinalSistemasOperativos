#include "desktop_apps.h"
#include "ramfs_disk.h"
#include "keyboard.h"
#include "string.h"

#define WHITE 0xe7e8df
#define FIELD 0x0a0e14
#define SNAKE_COLS 22
#define SNAKE_ROWS 14

static void snake_food(struct desktop_app *app)
{
    typeof(app->snake) *s = &app->snake;
    s->random = s->random * 1664525u + 1013904223u;
    unsigned cell = s->random % (SNAKE_COLS * SNAKE_ROWS);
    for (unsigned attempt = 0; attempt < SNAKE_COLS * SNAKE_ROWS; attempt++) {
        int x = cell % SNAKE_COLS, y = cell / SNAKE_COLS;
        unsigned i = 0;
        while (i < s->count && (s->x[i] != x || s->y[i] != y)) i++;
        if (i == s->count) {
            s->food_x = x;
            s->food_y = y;
            return;
        }
        cell = (cell + 1) % (SNAKE_COLS * SNAKE_ROWS);
    }
}

void app_init(struct desktop_app *app, enum app_kind kind, const char *title)
{
    memset(app, 0, sizeof(*app));
    app->kind = kind;
    app->title = title;
    if (kind == APP_EDITOR) {
        app->editor.name = title;
        size_t size = 0;
        int read = ramfs_read(title, app->editor.text, RAMFS_DATA_MAX, &size);
        text_edit_reset(&app->editor.edit, size);
        app->editor.text[size] = 0;
        app->editor.status = read == RAMFS_OK ? "Ctrl+S guarda | RAMFS" : "Archivo nuevo | Ctrl+S";
    } else if (kind == APP_BRICK) {
        app->brick = (typeof(app->brick)){.x=80,.y=78,.dx=2,.dy=-2,.paddle=70,.bricks=0x1fffffu};
    } else if (kind == APP_FLAP) {
        app->flap.player_y = 60;
        app->flap.obstacle_x = APP_WIDTH - 14;
        app->flap.gap_y = 55;
    } else if (kind == APP_SNAKE) {
        app->snake.count = 3;
        app->snake.dx = 1;
        app->snake.random = 42;
        for (unsigned i = 0; i < 3; i++) {
            app->snake.x[i] = 8 - i;
            app->snake.y[i] = 6;
        }
        snake_food(app);
    }
}

int app_store_editor(struct desktop_app* app)
{
    typeof(app->editor)* ed = &app->editor;
    int result = ramfs_write(ed->name, ed->text, ed->edit.length);
    if (result == RAMFS_NOT_FOUND) {
        result = ramfs_create(ed->name);
        if (result == RAMFS_OK) {
            result = ramfs_write(ed->name, ed->text, ed->edit.length);
            if (result != RAMFS_OK) ramfs_remove(ed->name);
        }
    }
    app->dirty = result != RAMFS_OK;
    ed->status = result == RAMFS_OK ? "Guardado en RAMFS" : "Error al guardar";
    return result == RAMFS_OK;
}

static void editor_key(struct desktop_app *app, int key)
{
    typeof(app->editor) *ed = &app->editor;
    if (key == KEY_SAVE) {
        if (app_store_editor(app) && ramfs_disk_available())
            ed->status = ramfs_disk_sync() ? "Guardado en disco" : "Solo RAM: ver diskinfo";
        return;
    }
    enum text_result result = text_edit_key(&ed->edit, ed->text, ramfs_data_limit(), key, 1);
    if (result == TEXT_LIMIT) {
        ed->status = "Limite del archivo";
    } else if (result == TEXT_CHANGED) {
        app->dirty = 1;
        ed->status = "* Ctrl+S guarda | RAMFS";
    }
}

void app_key(struct desktop_app *app, int key)
{
    if (app->kind == APP_EDITOR) editor_key(app, key);
    else if (app->kind == APP_BRICK) {
        int *paddle = &app->brick.paddle;
        if (key == KEY_LEFT || key == 'a') *paddle -= 9;
        if (key == KEY_RIGHT || key == 'd') *paddle += 9;
        if (*paddle < 4) *paddle = 4;
        if (*paddle > APP_WIDTH - 40) *paddle = APP_WIDTH - 40;
    } else if (app->kind == APP_FLAP) {
        if (key == ' ' || key == KEY_UP) app->flap.speed = -5;
    } else if (app->kind == APP_SNAKE) {
        typeof(app->snake) *s = &app->snake;
        if ((key == KEY_LEFT || key == 'a') && s->x[0] == s->x[1]) { s->dx = -1; s->dy = 0; }
        if ((key == KEY_RIGHT || key == 'd') && s->x[0] == s->x[1]) { s->dx = 1; s->dy = 0; }
        if ((key == KEY_UP || key == 'w') && s->y[0] == s->y[1]) { s->dy = -1; s->dx = 0; }
        if ((key == KEY_DOWN || key == 's') && s->y[0] == s->y[1]) { s->dy = 1; s->dx = 0; }
    }
}

static void brick_step(struct desktop_app *app)
{
    typeof(app->brick) *b = &app->brick;
    b->x += b->dx;
    b->y += b->dy;
    if (b->x <= 2 || b->x >= APP_WIDTH - 5) b->dx = -b->dx;
    if (b->y <= 14) b->dy = 2;
    if (b->y >= 114 && b->y <= 118 && b->dy > 0 &&
        b->x >= b->paddle - 2 && b->x < b->paddle + 36) b->dy = -2;
    if (b->y > APP_HEIGHT - 6) {
        b->x = b->paddle + 16;
        b->y = 94;
        b->dy = -2;
    }
    int col = (b->x - 8) / 24, row = (b->y - 21) / 10;
    if (b->x >= 8 && b->y >= 21 && col < 7 && row < 3) {
        unsigned bit = 1u << (row * 7 + col);
        if (b->bricks & bit) {
            b->bricks &= ~bit;
            b->dy = -b->dy;
            if (!b->bricks) b->bricks = 0x1fffffu;
        }
    }
}

static void snake_step(struct desktop_app *app)
{
    typeof(app->snake) *s = &app->snake;
    int x = (s->x[0] + s->dx + SNAKE_COLS) % SNAKE_COLS;
    int y = (s->y[0] + s->dy + SNAKE_ROWS) % SNAKE_ROWS;
    int grows = x == s->food_x && y == s->food_y &&
        s->count < sizeof(s->x);
    unsigned solid = s->count - (unsigned)!grows;
    for (unsigned i = 0; i < solid; i++) {
        if (x == s->x[i] && y == s->y[i]) {
            app_init(app, APP_SNAKE, app->title);
            return;
        }
    }
    if (grows) s->count++;
    for (unsigned i = s->count - 1; i > 0; i--) {
        s->x[i] = s->x[i-1];
        s->y[i] = s->y[i-1];
    }
    s->x[0] = x;
    s->y[0] = y;
    if (x == s->food_x && y == s->food_y) snake_food(app);
}

static void flap_step(struct desktop_app *app)
{
    typeof(app->flap)* game = &app->flap;
    if (game->speed < 7) game->speed++;
    game->player_y += game->speed;
    game->obstacle_x -= 3;
    if (game->obstacle_x < -14) {
        game->obstacle_x = APP_WIDTH;
        game->hops++;
        game->gap_y = 20 + (game->hops * 23) % 65;
    }
    if (game->player_y < 15 || game->player_y > APP_HEIGHT - 11 ||
        (game->obstacle_x < 53 && game->obstacle_x + 14 > 43 &&
         (game->player_y < game->gap_y || game->player_y + 7 > game->gap_y + 38))) {
        game->player_y = 60;
        game->speed = 0;
        game->obstacle_x = APP_WIDTH - 14;
    }
}

void app_tick(struct desktop_app *app, uint32_t frame)
{
    if (app->kind == APP_BRICK) brick_step(app);
    if (app->kind == APP_FLAP) flap_step(app);
    if (app->kind == APP_SNAKE && frame % 5 == 0) snake_step(app);
}

static void draw_editor(struct desktop_app *app, struct surface s)
{
    typeof(app->editor) *ed = &app->editor;
    unsigned columns = (s.width - 12) / 6;
    unsigned rows = (s.height - 25) / 10;
    unsigned caret_row = 0, caret_col = 0;
    for (unsigned i = 0; i < ed->edit.cursor; ++i) {
        if (ed->text[i] == '\n' || ++caret_col == columns) {
            ++caret_row;
            caret_col = 0;
        }
    }
    unsigned skip = caret_row >= rows ? caret_row - rows + 1 : 0;
    unsigned row = 0, col = 0;
    for (unsigned i = 0; i < ed->edit.length && row < skip + rows; ++i) {
        char c = ed->text[i];
        if (row >= skip && c != '\n') {
            int x = 6 + col * 6, y = 8 + (row - skip) * 10;
            char letter[] = {c, 0};
            if (text_edit_selected(&ed->edit, i)) surface_fill(s, x, y - 1, 6, 9, 0x42627c);
            surface_text(s, x, y, letter, 1, WHITE);
        }
        if (c == '\n' || ++col == columns) { ++row; col = 0; }
    }
    surface_fill(s, 6 + caret_col * 6, 16 + (caret_row - skip) * 10, 5, 1, 0x83dfc5);
    surface_fill(s, 0, s.height - 15, s.width, 15, 0x1e252b);
    surface_text(s, 5, s.height - 11, ed->status, 1, WHITE);
}

void app_draw(struct desktop_app *app, struct surface s)
{
    surface_fill(s, 0, 0, s.width, s.height, FIELD);
    if (app->kind == APP_EDITOR) draw_editor(app, s);
    else if (app->kind == APP_BRICK) {
        typeof(app->brick) *b = &app->brick;
        surface_text(s, 8, 4, "BRICK  |  A / D", 1, 0x9fbbd6);
        for (unsigned i = 0; i < 21; i++)
            if (b->bricks & (1u << i)) {
                static const uint32_t colors[] = {0x588bfa,0x8c6be4,0xc185d4};
                surface_fill(s, 8 + i % 7 * 24, 21 + i / 7 * 10, 21, 7, colors[i/7]);
            }
        surface_fill(s, b->paddle, 118, 36, 4, 0xe66b51);
        surface_fill(s, b->x, b->y, 4, 4, WHITE);
    } else if (app->kind == APP_FLAP) {
        typeof(app->flap)* game = &app->flap;
        surface_text(s, 8, 4, "FLAP | ESPACIO / ARRIBA", 1, 0x9fbbd6);
        surface_fill(s, game->obstacle_x, 16, 14, game->gap_y - 16, 0x55ba8c);
        surface_fill(s, game->obstacle_x, game->gap_y + 38, 14,
                     APP_HEIGHT - game->gap_y - 38, 0x55ba8c);
        surface_fill(s, 43, game->player_y, 9, 7, 0xe7ba71);
    } else if (app->kind == APP_SNAKE) {
        typeof(app->snake) *a = &app->snake;
        surface_text(s, 8, 4, "SNAKE  |  WASD", 1, 0x9fbbd6);
        surface_fill(s, 5, 16, SNAKE_COLS * 8, SNAKE_ROWS * 8, 0x10201e);
        for (unsigned n = 0; n < a->count; n++)
            surface_fill(s, 5 + a->x[n]*8, 16 + a->y[n]*8, 7, 7, n ? 0x55ba8c : 0xa3ed87);
        surface_fill(s, 6 + a->food_x*8, 17 + a->food_y*8, 5, 5, 0xe66b51);
    }
}
