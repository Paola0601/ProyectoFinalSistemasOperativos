#include "framebuffer.h"
#include "keyboard.h"
#include "minios_doom.h"
#include "pit.h"
#include "serial.h"
#include "string.h"
#include "PureDOOM.h"

#define GAME_W 320
#define GAME_H 200
#define PIT_TICKS_PER_SECOND 100u
#define HEAP_BYTES (12u * 1024u * 1024u)
#define HEAP_ALIGNMENT 16u

/* Memoria privada de la compilacion opcional. El gestor de frames reserva
 * esta region con el BSS del kernel y protege el WAD como modulo de arranque. */
struct allocation {
    size_t bytes;
    struct allocation* next;
    int used;
} __attribute__((aligned(HEAP_ALIGNMENT)));

static _Alignas(HEAP_ALIGNMENT) unsigned char heap[HEAP_BYTES];
static struct allocation* blocks;
static uint32_t game_pixels[GAME_W * GAME_H];
static const unsigned char* wad;
static uint32_t wad_size;

static void* engine_exit_context[5];
static int initialized, stopped, exit_result;
static uint32_t entered_at, played_ticks;

struct wad_file { uint32_t position; int open; };
static struct wad_file files[4];

static uint32_t read_u32(const unsigned char* p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void minios_doom_mount(uint32_t mbi)
{
    /* frames_init ya valido todas las etiquetas Multiboot2 y sus tamaños. */
    const unsigned char* start = (const unsigned char*)mbi;
    uint32_t total = read_u32(start);
    for (uint32_t offset = 8; offset < total;) {
        const unsigned char* tag = start + offset;
        uint32_t type = read_u32(tag);
        uint32_t size = read_u32(tag + 4);
        if (type == 0) break;
        if (type == 3 && size >= 16 + sizeof("freedoom2.wad") &&
            !memcmp(tag + 16, "freedoom2.wad", sizeof("freedoom2.wad"))) {
            uint32_t address = read_u32(tag + 8), end = read_u32(tag + 12);
            if (address < 0x100000 || end - address < 12 || end > 0x40000000) return;
            const unsigned char* bytes = (const unsigned char*)address;
            uint32_t length = end - address;
            uint32_t items = read_u32(bytes + 4), directory = read_u32(bytes + 8);
            if (memcmp(bytes, "IWAD", 4) || !items || directory > length ||
                items > (length - directory) / 16u) return;
            for (uint32_t i = 0; i < items; ++i) {
                const unsigned char* entry = bytes + directory + i * 16u;
                uint32_t position = read_u32(entry), length_in_wad = read_u32(entry + 4);
                if (position > length || length_in_wad > length - position) return;
            }
            wad = bytes;
            wad_size = length;
            return;
        }
        offset += (size + 7u) & ~7u;
    }
}

int minios_doom_available(void) { return wad != 0; }

static void stop_engine(int code)
{
    exit_result = code;
    stopped = 1;
    __builtin_longjmp(engine_exit_context, 1);
}

static void* game_alloc(int bytes)
{
    if (bytes < 0 || (size_t)bytes > HEAP_BYTES - sizeof(struct allocation))
        stop_engine(1);
    size_t needed = ((size_t)bytes + HEAP_ALIGNMENT - 1u) & ~(HEAP_ALIGNMENT - 1u);
    if (!needed) needed = HEAP_ALIGNMENT;
    for (struct allocation* block = blocks; block; block = block->next) {
        if (block->used || block->bytes < needed) continue;
        if (block->bytes - needed >= sizeof(*block) + HEAP_ALIGNMENT) {
            struct allocation* tail = (struct allocation*)((unsigned char*)(block + 1) + needed);
            tail->bytes = block->bytes - needed - sizeof(*tail);
            tail->next = block->next;
            tail->used = 0;
            block->next = tail;
            block->bytes = needed;
        }
        block->used = 1;
        return block + 1;
    }
    serial_write("[freedoom] espacio del motor agotado\n");
    stop_engine(1);
    return 0;
}

static void game_free(void* data)
{
    if (!data) return;
    struct allocation* block = (struct allocation*)data - 1;
    block->used = 0;
    for (block = blocks; block && block->next;) {
        if (block->used || block->next->used) block = block->next;
        else {
            block->bytes += sizeof(*block) + block->next->bytes;
            block->next = block->next->next;
        }
    }
}

static void* wad_open(const char* name, const char* mode)
{
    /* PureDOOM busca doom2.wad para IWAD comerciales. La unica ruta de
       lectura aqui entrega Freedoom Phase 2, montado como modulo de GRUB. */
    if (strcmp(name, "./doom2.wad") || strcmp(mode, "rb")) return 0;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        if (files[i].open) continue;
        files[i] = (struct wad_file){0, 1};
        return &files[i];
    }
    return 0;
}

static void wad_close(void* handle) { ((struct wad_file*)handle)->open = 0; }

static int wad_read(void* handle, void* output, int count)
{
    if (count <= 0) return 0;
    struct wad_file* file = handle;
    uint32_t left = wad_size - file->position;
    uint32_t n = (uint32_t)count < left ? (uint32_t)count : left;
    memcpy(output, wad + file->position, n);
    file->position += n;
    return (int)n;
}

static int wad_write(void* handle, const void* data, int size)
{
    (void)handle;
    (void)data;
    (void)size;
    return 0;
}

static int wad_seek(void* handle, int offset, doom_seek_t from)
{
    struct wad_file* file = handle;
    int64_t base;
    switch (from) {
    case DOOM_SEEK_CUR: base = file->position; break;
    case DOOM_SEEK_END: base = wad_size; break;
    case DOOM_SEEK_SET: base = 0; break;
    default: return -1;
    }
    int64_t target = base + offset;
    if (target < 0 || target > wad_size) return -1;
    file->position = (uint32_t)target;
    return 0;
}

static int wad_tell(void* handle) { return (int)((struct wad_file*)handle)->position; }
static int wad_eof(void* handle) { return ((struct wad_file*)handle)->position == wad_size; }

static char* engine_env(const char* name)
{
    static char root[] = ".";
    return !strcmp(name, "HOME") || !strcmp(name, "DOOMWADDIR") ? root : 0;
}

static void engine_time(int* sec, int* usec)
{
    uint32_t ticks = played_ticks + (pit_ticks() - entered_at);
    /* PureDOOM usa segundo cero como marcador de reloj no inicializado. */
    *sec = 1 + (int)(ticks / PIT_TICKS_PER_SECOND);
    *usec = (int)(ticks % PIT_TICKS_PER_SECOND) * 10000;
}

static void engine_start(void)
{
    /* El resto del kernel usa -mgeneral-regs-only. El motor exclusivo usa x87. */
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0,%0" : "=r"(cr0));
    cr0 = (cr0 & ~0x0cu) | 2u;
    __asm__ volatile ("mov %0,%%cr0; fninit" :: "r"(cr0) : "memory");

    blocks = (struct allocation*)heap;
    *blocks = (struct allocation){sizeof(heap) - sizeof(*blocks), 0, 0};
    static char* args[] = {"freedoom", "-warp", "1", 0};
    doom_set_print(serial_write);
    doom_set_malloc(game_alloc, game_free);
    doom_set_file_io(wad_open, wad_close, wad_read, wad_write, wad_seek, wad_tell, wad_eof);
    doom_set_gettime(engine_time);
    doom_set_exit(stop_engine);
    doom_set_getenv(engine_env);
    doom_init(3, args, DOOM_FLAG_HIDE_MOUSE_OPTIONS | DOOM_FLAG_HIDE_SOUND_OPTIONS |
                       DOOM_FLAG_HIDE_MUSIC_OPTIONS);
    initialized = 1;
    serial_write("[freedoom] motor inicializado\n");
}

static const doom_key_t extended_keys[128] = {
    [0x1c] = DOOM_KEY_ENTER, [0x1d] = DOOM_KEY_CTRL,
    [0x48] = DOOM_KEY_UP_ARROW, [0x50] = DOOM_KEY_DOWN_ARROW,
    [0x4b] = DOOM_KEY_LEFT_ARROW, [0x4d] = DOOM_KEY_RIGHT_ARROW,
};

static const doom_key_t keys[128] = {
    [0x01] = DOOM_KEY_ESCAPE, [0x15] = DOOM_KEY_Y, [0x31] = DOOM_KEY_N,
    [0x1c] = DOOM_KEY_ENTER, [0x1d] = DOOM_KEY_CTRL, [0x39] = DOOM_KEY_SPACE,
    [0x2a] = DOOM_KEY_SHIFT, [0x36] = DOOM_KEY_SHIFT,
    [0x33] = DOOM_KEY_COMMA, [0x34] = DOOM_KEY_PERIOD, [0x0f] = DOOM_KEY_TAB,
    [0x02] = DOOM_KEY_1, [0x03] = DOOM_KEY_2, [0x04] = DOOM_KEY_3,
    [0x05] = DOOM_KEY_4, [0x06] = DOOM_KEY_5, [0x07] = DOOM_KEY_6, [0x08] = DOOM_KEY_7,
};

static void render_frame(void)
{
    const unsigned char* rgb = doom_get_framebuffer(3);
    for (size_t i = 0; i < GAME_W * GAME_H; ++i)
        game_pixels[i] = ((uint32_t)rgb[3 * i] << 16) |
                         ((uint32_t)rgb[3 * i + 1] << 8) | rgb[3 * i + 2];
    struct surface canvas = fb_canvas();
    struct surface image = {game_pixels, GAME_W, GAME_H, GAME_W};
    surface_blit_scaled(canvas, 0, 32, image, 2);
    fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
}

static void play(void)
{
    uint8_t pressed[256] = {0};
    int extended = 0;
    int pause = 0;
    uint32_t next_frame = pit_ticks();
    for (;;) {
        int code;
        unsigned budget = 64;
        while (budget-- && (code = keyboard_try_getchar()) >= 0) {
            if (pause) { pause--; continue; }
            if (code == 0xe1) { pause = 5; extended = 0; continue; }
            if (code == 0xe0) { extended = 1; continue; }
            unsigned keycode = (unsigned)code & 0x7f;
            int down = !(code & 0x80);
            if (!extended && keycode == 0x44 && down) {
                for (unsigned key = 0; key < sizeof(pressed); ++key)
                    if (pressed[key]) doom_key_up((doom_key_t)key);
                return;
            }
            doom_key_t key = extended ? extended_keys[keycode] : keys[keycode];
            extended = 0;
            if (!key || pressed[key] == down) continue;
            pressed[key] = (uint8_t)down;
            if (down) doom_key_down(key);
            else doom_key_up(key);
        }
        uint32_t now = pit_ticks();
        if (now - next_frame >= 3) {
            next_frame = now;
            doom_update();
            render_frame();
        }
        __asm__ volatile ("hlt");
    }
}

const char* minios_doom_play(void)
{
    if (!fb_ready()) return "Freedoom necesita el modo grafico de miniOS";
    if (!minios_doom_available()) return "Freedoom: inicia con make run-doom";
    if (stopped) return "Reinicia miniOS para iniciar otra partida";
    struct surface canvas = fb_canvas();
    surface_fill(canvas, 0, 0, FB_WIDTH, FB_HEIGHT, 0x10151b);
    surface_text(canvas, 16, 13, "FREEDOOM   F10: volver a miniOS", 1, 0xe7e8df);
    surface_text(canvas, 16, 450, "Flechas: mover   Ctrl: disparar   Espacio: usar   Esc: menu", 1, 0xb6c9d0);
    fb_present(0, 0, FB_WIDTH, FB_HEIGHT);
    keyboard_scan_mode(1);
    entered_at = pit_ticks();
    if (!__builtin_setjmp(engine_exit_context)) {
        if (!initialized) engine_start();
        serial_write("[freedoom] partida activa\n");
        play();
    }
    played_ticks += pit_ticks() - entered_at;
    keyboard_scan_mode(0);
    serial_write("[freedoom] de vuelta en miniOS\n");
    return exit_result ? "Error de Freedoom. Consulta el registro serie." : 0;
}
