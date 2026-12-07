#include "desktop_tools.h"
#include "console.h"
#include "desktop.h"
#include "process.h"
#include "frames.h"
#include "pit.h"
#include "ramfs.h"
#include "ramfs_disk.h"
#include "keyboard.h"
#include "string.h"

#define TEXT 0xe7e8df
#define AQUA 0x86dbc3
#define DIM 0xa9bdce

#define TERM_CELL_WIDTH 6
#define TERM_CELL_HEIGHT 10
#define TERM_PADDING 4
#define SCROLL_WIDTH 8
#define SCROLL_TOP 6
#define SCROLL_THUMB 9
#define TERM_MAX_COLUMNS (FB_WIDTH / TERM_CELL_WIDTH)

void terminal_scroll(struct desktop_terminal* term, int rows)
{
    if (term->live) {
        int next = term->live_offset - rows;
        if (next < 0) next = 0;
        if (next > term->live_limit) next = term->live_limit;
        term->live_offset = next;
        return;
    }
    int next = (int)term->view_offset + rows;
    int limit = term->scroll_limit;
    if (next < 0) next = 0;
    if (next > limit) next = limit;
    term->view_offset = next;
}

static int scroll_range(const struct desktop_terminal* term)
{
    return (int)term->page_rows * TERM_CELL_HEIGHT - 5 - SCROLL_THUMB;
}

void terminal_drag_scroll(struct desktop_terminal* term, int y)
{
    if (term->live) {
        int travel = term->live_rail - SCROLL_THUMB;
        if (travel <= 0) return;
        int pos = y - term->live_top - SCROLL_THUMB / 2;
        if (pos < 0) pos = 0;
        if (pos > travel) pos = travel;
        term->live_offset = (pos * term->live_limit + travel / 2) / travel;
        return;
    }
    int range = scroll_range(term);
    if (range <= 0) return;
    int position = y - SCROLL_TOP - SCROLL_THUMB / 2;
    if (position <= SCROLL_THUMB / 2) term->view_offset = term->scroll_limit;
    else if (position >= range - SCROLL_THUMB / 2) term->view_offset = 0;
    else term->view_offset = (unsigned)(range - position) * term->scroll_limit / (unsigned)range;
}

int terminal_scrollbar(struct desktop_terminal* term, int width, int x, int y)
{
    if (term->live) {
        if (!term->live_limit || x < width - SCROLL_WIDTH || y < term->live_top ||
            y >= term->live_top + term->live_rail) return 0;
        terminal_drag_scroll(term, y);
        return 1;
    }
    if (!term->scroll_limit || x < width - SCROLL_WIDTH || y < SCROLL_TOP ||
        y >= SCROLL_TOP + scroll_range(term) + SCROLL_THUMB) return 0;
    terminal_drag_scroll(term, y);
    return 1;
}

static void term_put(void* context, char c)
{
    struct desktop_terminal* term = context;
    if (c == '\t') c = ' ';
    if (c != '\n' && (c < 32 || c > 126)) return;
    term->output_cursor = term->output_anchor = 0;
    if (term->output_size == TERM_SCROLLBACK_BYTES) {
        term->output_start = (term->output_start + 1) % TERM_SCROLLBACK_BYTES;
        term->output_size--;
    }
    unsigned end = (term->output_start + term->output_size) % TERM_SCROLLBACK_BYTES;
    term->output[end] = c;
    term->output_size++;
}

static void term_clear(void* context)
{
    struct desktop_terminal* term = context;
    term->output_start = term->output_size = 0;
    term->output_cursor = term->output_anchor = 0;
    term->view_offset = term->scroll_limit = 0;
}

static char term_byte(const struct desktop_terminal* term, unsigned offset);

static int copy_output_selection(struct desktop_terminal* term)
{
    unsigned start = term->output_cursor, end = term->output_anchor;
    if (start > end) { start = end; end = term->output_cursor; }
    if (start == end) return 0;
    if (end - start > RAMFS_DATA_MAX) return 0;
    char text[RAMFS_DATA_MAX];
    for (unsigned i = start; i < end; ++i) text[i - start] = term_byte(term, i);
    text_clipboard_copy(text, end - start);
    return 1;
}

static void term_message(struct desktop_terminal* term, const char* message)
{
    while (*message) term_put(term, *message++);
}

static void reset_input(struct desktop_terminal* term)
{
    term->input[0] = 0;
    text_edit_reset(&term->edit, 0);
    term->history_offset = 0;
}

void terminal_key(struct desktop_terminal* term, int key)
{
    if (term->live) {
        if (key == 'q' || key == KEY_COPY) term->live = 0;
        if (key == KEY_UP) terminal_scroll(term, 1);
        if (key == KEY_DOWN) terminal_scroll(term, -1);
        if (key == KEY_PAGE_UP) terminal_scroll(term, term->live_rows);
        if (key == KEY_PAGE_DOWN) terminal_scroll(term, -term->live_rows);
        if (key == KEY_HOME) term->live_offset = 0;
        if (key == KEY_END) term->live_offset = term->live_limit;
        return;
    }
    if (term->pinky_pid && !process_pinky_waiting(term->pinky_pid)) {
        term->pinky_pid = 0;
        reset_input(term);
    }
    int page = term->page_rows > 1 ? (int)term->page_rows - 1 : 1;
    if (key == KEY_PAGE_UP) { terminal_scroll(term, page); return; }
    if (key == KEY_PAGE_DOWN) { terminal_scroll(term, -page); return; }
    if (key == KEY_SCROLL_UP) { terminal_scroll(term, 1); return; }
    if (key == KEY_SCROLL_DOWN) { terminal_scroll(term, -1); return; }
    if (key == KEY_HOME && !term->edit.length) { term->view_offset = term->scroll_limit; return; }
    if (key == KEY_END && term->view_offset) { term->view_offset = 0; return; }
    if (key == KEY_UP || key == KEY_DOWN) {
        if (term->view_offset) { terminal_scroll(term, key == KEY_UP ? 1 : -1); return; }
        if (term->edit.lost || term->pinky_pid) return;
        const char* line = shell_history_recall(&term->history_offset, term->history_draft,
                                               term->input, term->edit.length, key == KEY_UP);
        if (line) {
            unsigned length = strlen(line);
            memcpy(term->input, line, length + 1);
            text_edit_reset(&term->edit, length);
        }
        return;
    }
    if (key == KEY_TERM_COPY) {
        if (!copy_output_selection(term))
            (void)text_edit_key(&term->edit, term->input, SHELL_MAX_LINE - 1, KEY_COPY, 0);
        return;
    }
    if (key == KEY_COPY) {
        term->view_offset = 0;
        if (term->pinky_pid) {
            process_pinky_cancel(term->pinky_pid);
            term->pinky_pid = 0;
        }
        term_message(term, "^C\n");
        reset_input(term);
        return;
    }
    if (key == '\n') {
        term->view_offset = 0;
        if (term->edit.lost) term_message(term, "Orden demasiado larga.\n");
        else {
            term_message(term, "> ");
            term_message(term, term->input);
            term_put(term, '\n');
            console_capture(term_put, term_clear, term);
            if (term->pinky_pid) {
                if (!process_pinky_input(term->pinky_pid, term->input)) term->pinky_pid = 0;
            } else {
                term->live_offset = term->live_sample_valid = 0;
                shell_window_execute(term->input, &term->pinky_pid, &term->live);
            }
            console_capture(0, 0, 0);
        }
        reset_input(term);
        return;
    }
    if (key == KEY_PASTE) return;
    if (key == KEY_TERM_PASTE) key = KEY_PASTE;
    enum text_result edit = text_edit_key(&term->edit, term->input, SHELL_MAX_LINE - 1, key, 0);
    if (edit != TEXT_IGNORED) {
        term->view_offset = 0;
        term->output_cursor = term->output_anchor = 0;
    }
    if (edit == TEXT_MULTILINE) term_message(term, "TERM solo pega una linea.\n");
}

struct output_cursor {
    unsigned offset;
    int finished;
};

static char term_byte(const struct desktop_terminal* term, unsigned offset)
{
    return term->output[(term->output_start + offset) % TERM_SCROLLBACK_BYTES];
}

/* El historial guarda saltos reales. Las lineas visuales dependen del ancho
   actual; leer al redimensionar nunca altera la salida almacenada. */
static int next_output_line(const struct desktop_terminal* term, unsigned columns,
                            struct output_cursor* cursor, char* text)
{
    if (cursor->finished) return 0;
    unsigned length = 0;
    while (cursor->offset < term->output_size && length < columns) {
        char c = term_byte(term, cursor->offset);
        if (c == '\n') break;
        if (text) text[length] = c;
        length++;
        cursor->offset++;
    }
    if (cursor->offset == term->output_size) cursor->finished = 1;
    else if (term_byte(term, cursor->offset) == '\n') cursor->offset++;
    if (text) text[length] = 0;
    return 1;
}

int terminal_select(struct desktop_terminal* term, int width, int x, int y, int begin)
{
    if (begin && (y < 6 || y >= 6 + (int)term->page_rows * TERM_CELL_HEIGHT)) return 0;
    unsigned columns = (width - 2 * TERM_PADDING - SCROLL_WIDTH) / TERM_CELL_WIDTH;
    int row = (y - 6) / TERM_CELL_HEIGHT;
    if (row < 0) row = 0;
    if (row >= (int)term->page_rows) row = (int)term->page_rows - 1;
    unsigned target = term->scroll_limit - term->view_offset + (unsigned)row;
    struct output_cursor cursor = {0};
    unsigned start = 0;
    for (unsigned i = 0; i < target && next_output_line(term, columns, &cursor, 0); ++i) {}
    start = cursor.offset;
    unsigned col = x <= TERM_PADDING ? 0 : (unsigned)(x - TERM_PADDING) / TERM_CELL_WIDTH;
    if (col > columns) col = columns;
    while (col-- && start < term->output_size && term_byte(term, start) != '\n') ++start;
    if (begin) term->output_anchor = start;
    term->output_cursor = start;
    return 1;
}

static void draw_number(struct surface s, int x, int y, uint32_t number);

enum { LIVE_CPU_PERIOD = 50, LIVE_EXIT_WIDTH = 43 };

int terminal_live_exit(struct desktop_terminal* term, int w, int x, int y)
{
    if (!term->live || x < w - LIVE_EXIT_WIDTH - 3 || y < 2 || y >= 16) return 0;
    term->live = 0;
    return 1;
}

static int live_percent(uint32_t ticks, uint32_t interval)
{
    if (ticks >= interval) return 100;
    while (interval > 0xffffffffu / 100) { interval >>= 1; ticks >>= 1; }
    return ticks * 100 / interval;
}

static int live_processes(struct desktop_terminal* term, struct process_summary* rows, int* tracked_cpu)
{
    uint32_t now = pit_ticks(), elapsed = now - term->live_sample_tick;
    int sample = !term->live_sample_valid || elapsed >= LIVE_CPU_PERIOD;
    int count = 0;
    *tracked_cpu = -1;
    for (size_t i = 0; i < PROCESS_SUMMARY_SLOTS; ++i) {
        struct process_summary* p = &rows[count];
        if (!process_summary_at(i, p)) {
            term->live_sample[i].pid = 0;
            continue;
        }
        ++count;
        typeof(term->live_sample[0])* prev = &term->live_sample[i];
        if (sample) {
            prev->cpu = term->live_sample_valid && prev->pid == p->pid && p->ticks >= prev->ticks ?
                        live_percent(p->ticks - prev->ticks, elapsed) : -1;
            prev->pid = p->pid;
            prev->ticks = p->ticks;
        }
        if (prev->pid == p->pid && prev->cpu >= 0) {
            if (*tracked_cpu < 0) *tracked_cpu = 0;
            *tracked_cpu += prev->cpu;
        }
    }
    if (sample) {
        term->live_sample_tick = now;
        term->live_sample_valid = 1;
    }
    if (*tracked_cpu > 100) *tracked_cpu = 100;
    return count;
}

static int live_cpu(const struct desktop_terminal* term, uint32_t pid)
{
    for (size_t i = 0; i < PROCESS_SUMMARY_SLOTS; ++i)
        if (term->live_sample[i].pid == pid) return term->live_sample[i].cpu;
    return -1;
}

static void live_draw_cpu(struct surface s, int x, int y, int value)
{
    if (value < 0) surface_text(s, x, y, "--", 1, DIM);
    else draw_number(s, x, y, value);
}

static void live_compact(struct surface s, int y, const struct process_summary* row, int cpu)
{
    draw_number(s, 4, y, row->pid);
    surface_text(s, 56, y, row->name, 1, TEXT);
    surface_text(s, 113, y, row->state, 1, AQUA);
    surface_text(s, 4, y + 10, "CPU %", 1, DIM);
    live_draw_cpu(s, 42, y + 10, cpu);
    surface_text(s, 91, y + 10, "RAM KiB", 1, DIM);
    draw_number(s, 140, y + 10, row->ram_kib);
    surface_text(s, 4, y + 20, "Total", 1, DIM);
    draw_number(s, 36, y + 20, row->elapsed);
    surface_text(s, 91, y + 20, "Espera", 1, DIM);
    draw_number(s, 133, y + 20, row->input_wait);
    surface_text(s, 4, y + 30, "CPU t", 1, DIM);
    draw_number(s, 36, y + 30, row->ticks);
    surface_text(s, 91, y + 30, "Turnos", 1, DIM);
    draw_number(s, 133, y + 30, row->turns);
}

enum { LIVE_WIDE_MIN = 530 };
static const int live_cols[] = {4, 68, 170, 229, 273, 326, 380, 438, 491};

static void live_wide(struct surface s, int y, const struct process_summary* row, int cpu)
{
    draw_number(s, live_cols[0], y, row->pid);
    surface_text(s, live_cols[1], y, row->name, 1, TEXT);
    surface_text(s, live_cols[2], y, row->state, 1, AQUA);
    live_draw_cpu(s, live_cols[3], y, cpu);
    draw_number(s, live_cols[4], y, row->ram_kib);
    draw_number(s, live_cols[5], y, row->ticks);
    draw_number(s, live_cols[6], y, row->elapsed);
    draw_number(s, live_cols[7], y, row->input_wait);
    draw_number(s, live_cols[8], y, row->turns);
}

static void terminal_live(struct desktop_terminal* term, struct surface s)
{
    surface_fill(s, 0, 0, s.width, s.height, 0x0a0e14);
    surface_text(s, 4, 5, "HTOP EN VIVO", 1, AQUA);
    surface_fill(s, s.width - LIVE_EXIT_WIDTH - 3, 2, LIVE_EXIT_WIDTH, 14, 0x37546a);
    surface_text(s, s.width - LIVE_EXIT_WIDTH + 3, 5, "Salir", 1, TEXT);

    struct process_summary rows[PROCESS_SUMMARY_SLOTS];
    int tracked_cpu;
    int count = live_processes(term, rows, &tracked_cpu);
    uint32_t available, used;
    frames_stats(&available, &used);
    surface_text(s, 4, 20, "RAM gestor KiB", 1, DIM);
    draw_number(s, 4, 30, used * (FRAME_SIZE / 1024));
    surface_text(s, 57, 30, "/", 1, DIM);
    draw_number(s, 68, 30, (used + available) * (FRAME_SIZE / 1024));
    surface_text(s, 4, 40, "CPU procesos %", 1, DIM);
    live_draw_cpu(s, 99, 40, tracked_cpu);

    int wide = s.width >= LIVE_WIDE_MIN;
    if (wide) {
        static const char* const titles[] = {
            "PID", "Programa", "Estado", "CPU%", "RAM KiB", "CPU t", "Total", "Espera", "Turnos"
        };
        surface_fill(s, 0, 52, s.width, 13, 0x253645);
        for (unsigned i = 0; i < sizeof(titles) / sizeof(*titles); ++i)
            surface_text(s, live_cols[i], 55, titles[i], 1, AQUA);
    }
    int top = wide ? 68 : 53, row_height = wide ? 12 : 40;
    term->live_top = top;
    term->live_rail = s.height - 14 - top;
    term->live_rows = term->live_rail / row_height;
    term->live_limit = count > term->live_rows ? count - term->live_rows : 0;
    terminal_scroll(term, 0);
    for (int i = 0; i < term->live_rows && term->live_offset + i < count; ++i) {
        const struct process_summary* row = &rows[term->live_offset + i];
        int y = top + i * row_height;
        if (i % 2 == 0) surface_fill(s, 0, y - 1, s.width - SCROLL_WIDTH, row_height, 0x121f29);
        if (wide) live_wide(s, y, row, live_cpu(term, row->pid));
        else live_compact(s, y, row, live_cpu(term, row->pid));
    }
    if (!count) surface_text(s, 4, top, "Sin procesos", 1, DIM);
    if (term->live_limit && term->live_rail > SCROLL_THUMB) {
        int x = s.width - SCROLL_WIDTH;
        int y = top + (term->live_rail - SCROLL_THUMB) * term->live_offset / term->live_limit;
        surface_fill(s, x, top, SCROLL_WIDTH, term->live_rail, 0x253645);
        surface_fill(s, x + 1, y, SCROLL_WIDTH - 1, SCROLL_THUMB, AQUA);
    }
    surface_text(s, 4, s.height - 10, wide ? "Tiempos en ticks de PIT   |   RePag/AvPag desplaza" :
                 "Esc/q/Ctrl+C sale", 1, DIM);
}

void terminal_draw(struct desktop_terminal* term, struct surface surface)
{
    if (term->live) { terminal_live(term, surface); return; }
    surface_fill(surface, 0, 0, surface.width, surface.height, 0x0a0e14);
    unsigned columns = (surface.width - 2 * TERM_PADDING - SCROLL_WIDTH) / TERM_CELL_WIDTH;
    unsigned page = (surface.height - 16) / TERM_CELL_HEIGHT;
    term->page_rows = page;
    struct output_cursor cursor = {0};
    unsigned total = 0;
    while (next_output_line(term, columns, &cursor, 0)) total++;
    unsigned limit = total > page ? total - page : 0;
    term->scroll_limit = limit;
    if (term->view_offset > limit) term->view_offset = limit;

    if (!term->output_size) {
        surface_text(surface, TERM_PADDING, 6, "Escribe help para empezar", 1, DIM);
        surface_text(surface, TERM_PADDING, 16, "RePag/AvPag: ver salida", 1, DIM);
    }
    else {
        unsigned first = limit - term->view_offset;
        unsigned end = total - term->view_offset;
        char line[TERM_MAX_COLUMNS + 1];
        cursor = (struct output_cursor){0};
        for (unsigned i = 0; i < end; i++) {
            unsigned start = cursor.offset;
            next_output_line(term, columns, &cursor, i < first ? 0 : line);
            if (i < first) continue;
            unsigned lo = term->output_anchor, hi = term->output_cursor;
            if (lo > hi) { lo = hi; hi = term->output_anchor; }
            int y = 6 + (i - first) * TERM_CELL_HEIGHT;
            for (unsigned col = 0; line[col]; ++col) {
                if (start + col >= lo && start + col < hi)
                    surface_fill(surface, TERM_PADDING + col * TERM_CELL_WIDTH, y - 1,
                                 TERM_CELL_WIDTH, 9, 0x42627c);
            }
            surface_text(surface, TERM_PADDING, y, line, 1, TEXT);
        }
    }
    int prompt_y = surface.height - TERM_CELL_HEIGHT;
    if (limit) {
        int range = scroll_range(term);
        int thumb = range * (limit - term->view_offset) / limit;
        int x = surface.width - SCROLL_WIDTH;
        surface_fill(surface, x, SCROLL_TOP, SCROLL_WIDTH, range + SCROLL_THUMB, 0x253645);
        surface_fill(surface, x + 1, SCROLL_TOP + thumb, SCROLL_WIDTH - 1, SCROLL_THUMB, AQUA);
    }
    if (surface.width >= 400) {
        surface_fill(surface, 0, surface.height - 15, surface.width, 1, 0x253645);
    }
    if (term->view_offset) {
        surface_text(surface, TERM_PADDING, prompt_y, "Salida anterior | Fin: volver", 1, AQUA);
        return;
    }
    surface_text(surface, TERM_PADDING, prompt_y, process_pinky_waiting(term->pinky_pid) ? "? " : "> ", 1, AQUA);
    text_edit_line(surface, TERM_PADDING + 2 * TERM_CELL_WIDTH, prompt_y,
                   columns - 3, 1, &term->edit, term->input, TEXT);
}

#define RECENT_MAX 5
static char recent_paths[RECENT_MAX][RAMFS_NAME_MAX + 1];

void browser_remember(const char* path)
{
    unsigned last = RECENT_MAX - 1;
    for (unsigned i = 0; i < RECENT_MAX; i++)
        if (!strcmp(recent_paths[i], path)) { last = i; break; }
    for (unsigned i = last; i > 0; i--)
        memcpy(recent_paths[i], recent_paths[i - 1], sizeof(recent_paths[i]));
    memcpy(recent_paths[0], path, strlen(path) + 1);
}

void browser_rebase_recent(const char* source, const char* destination)
{
    for (unsigned i = 0; i < RECENT_MAX && recent_paths[i][0]; ++i)
        ramfs_rebase_path(recent_paths[i], source, destination);
}

int browser_file_at(const struct desktop_browser* browser, int row, struct ramfs_info* info)
{
    size_t length = strlen(browser->path);
    if (browser->recent) {
        for (unsigned i = 0; i < RECENT_MAX && recent_paths[i][0]; i++) {
            for (size_t slot = 0; slot < RAMFS_MAX_FILES; slot++) {
                if (ramfs_stat(slot, info) != RAMFS_OK || info->directory ||
                    strcmp(info->name, recent_paths[i])) continue;
                if (row-- == 0) return 1;
                break;
            }
        }
        return 0;
    }
    for (size_t slot = 0; slot < RAMFS_MAX_FILES; slot++) {
        if (ramfs_stat(slot, info) != RAMFS_OK ||
            ramfs_parent_length(info->name) != length ||
            memcmp(info->name, browser->path, length)) continue;
        if (row-- == 0) return 1;
    }
    return 0;
}

int browser_count(const struct desktop_browser* browser)
{
    int count = 0;
    struct ramfs_info info;
    while (browser_file_at(browser, count, &info)) count++;
    return count;
}

static int browser_top(int selected, int visible)
{
    return selected < visible ? 0 : selected - visible + 1;
}

static void browser_action(struct desktop_browser* browser, int button)
{
    browser->status = 0;
    if (button == 2) {
        browser->recent = !browser->recent;
        browser->selected = 0;
    } else {
        browser->recent = 0;
        browser->mode = button == 0 ? NEW_NOTE : NEW_FOLDER;
        browser->name[0] = 0;
        text_edit_reset(&browser->edit, 0);
    }
}

static void browser_begin_entry(struct desktop_browser* browser, enum browser_mode mode)
{
    struct ramfs_info info;
    if (!browser_file_at(browser, browser->selected, &info)) {
        browser->status = "Selecciona una entrada";
        return;
    }
    memcpy(browser->source, info.name, sizeof(browser->source));
    browser->source_directory = info.directory;
    browser->name[0] = 0;
    text_edit_reset(&browser->edit, 0);
    browser->mode = mode;
    browser->status = 0;
}

static const char* browser_title(enum browser_mode mode)
{
    if (mode == RENAME_ENTRY) return "Nuevo nombre";
    if (mode == MOVE_ENTRY) return "Nueva ruta completa";
    return mode == NEW_NOTE ? "Nueva nota" : "Nueva carpeta";
}

static void browser_apply(struct desktop_browser* browser)
{
    char path[RAMFS_NAME_MAX + 1];
    int moving = browser->mode == MOVE_ENTRY || browser->mode == RENAME_ENTRY;
    const char* base = browser->mode == RENAME_ENTRY ? browser->source : browser->path;
    size_t parent = browser->mode == MOVE_ENTRY ? 0 : browser->mode == RENAME_ENTRY
                    ? ramfs_parent_length(base) : strlen(base);
    size_t length = strlen(browser->name);
    if (browser->edit.lost || !length || (parent && parent + 1 + length > RAMFS_NAME_MAX)) {
        browser->status = "Nombre vacio o ruta larga";
        return;
    }
    memcpy(path, base, parent);
    if (parent) path[parent++] = '/';
    memcpy(path + parent, browser->name, length + 1);
    int result = moving ? desktop_move_file(browser->source, path) :
                 browser->mode == NEW_NOTE ? ramfs_create(path) : ramfs_mkdir(path);
    if (result != RAMFS_OK) {
        browser->status = result == RAMFS_EXISTS ? "El nombre ya existe" :
            result == RAMFS_FULL ? "RAMFS lleno" :
            result == RAMFS_IO ? "Fallo el disco. Revisa diskinfo" :
            result == RAMFS_NOT_FOUND ? "Origen o carpeta inexistente" : "Nombre o ruta invalida";
        return;
    }
    browser->mode = BROWSE;
    if (moving) {
        browser->selected = 0;
        browser->status = ramfs_disk_available() ? "Movido y guardado" : "Movido en RAM";
        return;
    }
    browser->selected = browser_count(browser) - 1;
    browser->status = "Creado en RAMFS";
    if (ramfs_disk_available())
        browser->status = ramfs_disk_sync() ? "Guardado en disco" : "Solo RAM: ver diskinfo";
}

static void browser_delete(struct desktop_browser* browser)
{
    browser->mode = BROWSE;
    if (desktop_editor_in_tree(browser->source)) {
        browser->status = "Cierra la nota en el Bloc";
        return;
    }
    int result = browser->source_directory ? ramfs_remove_tree(browser->source) : ramfs_remove(browser->source);
    if (result != RAMFS_OK) {
        browser->status = "La entrada ya no existe";
        return;
    }
    int count = browser_count(browser);
    if (browser->selected >= count) browser->selected = count ? count - 1 : 0;
    browser->status = "Eliminado de RAMFS";
    if (ramfs_disk_available())
        browser->status = ramfs_disk_sync() ? "Eliminado y guardado" : "Solo RAM: ver diskinfo";
}

static void browser_open_usb(struct desktop_browser* browser)
{
    browser->mode = BROWSE_USB;
    desktop_usb_refresh(&browser->usb);
}

void browser_key(struct desktop_browser* browser, int key)
{
    if (key == KEY_USB && (browser->mode == BROWSE || browser->mode == BROWSE_USB)) {
        browser_open_usb(browser);
        return;
    }
    if (browser->mode == BROWSE_USB) { desktop_usb_key(&browser->usb, key); return; }
    browser->clicked = 0;
    if (browser->mode == BROWSE) {
        if (key == KEY_DELETE) {
            browser_begin_entry(browser, DELETE_ENTRY);
            return;
        }
        if (key == KEY_RENAME || key == KEY_MOVE) {
            browser_begin_entry(browser, key == KEY_RENAME ? RENAME_ENTRY : MOVE_ENTRY);
            return;
        }
        if (key == KEY_UP && browser->selected > 0) browser->selected--;
        if (key == KEY_DOWN && browser->selected + 1 < browser_count(browser)) browser->selected++;
        if (key == '\b') {
            if (browser->recent) browser->recent = 0;
            else browser->path[ramfs_parent_length(browser->path)] = 0;
            browser->selected = 0;
            browser->status = 0;
        }
        return;
    }
    if (browser->mode == DELETE_ENTRY) {
        if (key == '\n') browser_delete(browser);
        return;
    }
    if (key == '\n') { browser_apply(browser); return; }
    if (key == ' ' || (key == '/' && browser->mode != MOVE_ENTRY)) return;
    enum text_result result = text_edit_key(&browser->edit, browser->name, RAMFS_NAME_MAX, key, 0);
    if (result != TEXT_IGNORED)
        browser->status = browser->edit.lost ? "Nombre demasiado largo" :
                          result == TEXT_MULTILINE ? "El nombre debe estar en una linea" : 0;
}

#define EXP_SIDEBAR 132
#define EXP_ROW 114
#define EXP_ROW_HEIGHT 17
#define EXP_FOOTER 23

static int wide_rows(int height)
{
    return (height - EXP_FOOTER - EXP_ROW) / EXP_ROW_HEIGHT;
}

static void browser_root(struct desktop_browser* browser)
{
    browser->path[0] = 0;
    browser->selected = browser->recent = 0;
    browser->status = 0;
}

static int browser_select_row(struct desktop_browser* browser, int row)
{
    struct ramfs_info info;
    if (!browser_file_at(browser, row, &info)) return -1;
    if (browser->clicked == row + 1) return row;
    browser->selected = row;
    browser->clicked = row + 1;
    browser->status = 0;
    return -1;
}

int browser_click(struct desktop_browser* browser, int width, int height, int x, int y)
{
    if (browser->mode == BROWSE_USB) {
        if (!desktop_usb_click(&browser->usb, width, height, x, y)) browser->mode = BROWSE;
        return -1;
    }
    if (browser->mode == DELETE_ENTRY) {
        int left = width < 400 ? 4 : 148;
        int top = width < 400 ? 62 : 152;
        if (y >= top && y < top + 24) {
            if (x >= left && x < left + 74) browser_delete(browser);
            else if (x >= left + 84 && x < left + 164) browser->mode = BROWSE;
        }
        return -1;
    }
    if (browser->mode != BROWSE) return -1;
    if ((width < 400 && y < 14 && x >= width - 30) ||
        (width >= 400 && x < EXP_SIDEBAR && y >= 160 && y < 184)) {
        browser_open_usb(browser);
        return -1;
    }
    if (width < 400) {
        if (y >= 108 && y < 122) {
            browser->clicked = 0;
            if (x >= 136) browser_begin_entry(browser, DELETE_ENTRY);
            else browser_action(browser, x < 43 ? 0 : x < 91 ? 1 : 2);
        } else if (y >= 15 && y < 15 + FILE_ROWS * 10) {
            int row = browser_top(browser->selected, FILE_ROWS) + (y - 15) / 10;
            return browser_select_row(browser, row);
        }
        return -1;
    }
    if (x < EXP_SIDEBAR) {
        browser->clicked = 0;
        if (y >= 70 && y < 94) browser_root(browser);
        else if (y >= 100 && y < 124) browser_action(browser, 2);
        else if (y >= 130 && y < 154) browser_key(browser, '\b');
        else if (y >= 190 && y < 214) browser_begin_entry(browser, DELETE_ENTRY);
        return -1;
    }
    if (y >= 61 && y < 86) {
        browser->clicked = 0;
        if (x >= 146 && x < 236) browser_action(browser, 0);
        else if (x >= 248 && x < 358) browser_action(browser, 1);
        else if (x >= 366 && x < 459) browser_begin_entry(browser, RENAME_ENTRY);
        else if (x >= 470 && x < 558) browser_begin_entry(browser, MOVE_ENTRY);
        return -1;
    }
    int visible = wide_rows(height);
    if (y >= EXP_ROW && y < EXP_ROW + visible * EXP_ROW_HEIGHT)
        return browser_select_row(browser, browser_top(browser->selected, visible) + (y - EXP_ROW) / EXP_ROW_HEIGHT);
    return -1;
}

static void draw_number(struct surface surface, int x, int y, uint32_t number);

static void explorer_button(struct surface surface, int x, int y, int width,
                            int active, const char* label)
{
    surface_fill(surface, x, y, width, 24, active ? 0x21535e : 0x253849);
    surface_text(surface, x + 9, y + 9, label, 1, TEXT);
}

static void browser_confirm_delete(const struct desktop_browser* browser, struct surface surface)
{
    int wide = surface.width >= 400;
    int x = wide ? 148 : 4, y = wide ? 152 : 62;
    surface_text(surface, x, wide ? 78 : 8, "Confirmar eliminacion", wide ? 2 : 1, AQUA);
    surface_text(surface, wide ? x : 1, wide ? 107 : 26, browser->source, 1, TEXT);
    surface_text(surface, x, wide ? 125 : 44,
                 browser->source_directory ? "Borra todo su contenido" : "Se eliminara el archivo", 1, DIM);
    explorer_button(surface, x, y, 74, 0, "Eliminar");
    explorer_button(surface, x + 84, y, 80, 0, "Cancelar");
}

static void entry_icon(struct surface surface, int x, int y, int directory)
{
    uint32_t color = directory ? 0xe8b96c : 0x82bddd;
    surface_fill(surface, x, y + 2, 9, 7, color);
    if (directory) surface_fill(surface, x, y, 4, 2, color);
    else {
        surface_fill(surface, x + 2, y + 4, 5, 1, 0x345572);
        surface_fill(surface, x + 2, y + 6, 4, 1, 0x345572);
    }
}

static void browser_wide(const struct desktop_browser* browser, struct surface surface)
{
    int w = surface.width, h = surface.height;
    surface_fill(surface, 0, 0, w, h, 0x18222f);
    surface_fill(surface, 0, 0, w, 52, 0x223a49);
    surface_text(surface, 16, 10, "EXPLORADOR", 2, TEXT);
    surface_text(surface, 16, 34, "RAMFS /", 1, AQUA);
    surface_text(surface, 68, 34, browser->recent ? "Recientes" :
        (*browser->path ? browser->path : "Raiz"), 1, TEXT);
    surface_fill(surface, 0, 52, EXP_SIDEBAR, h - 52, 0x1a2c39);
    surface_fill(surface, EXP_SIDEBAR - 1, 52, 1, h - 52, 0x365364);
    explorer_button(surface, 10, 70, 110, !browser->recent && !*browser->path, "Raiz");
    explorer_button(surface, 10, 100, 110, browser->recent, "Recientes");
    explorer_button(surface, 10, 130, 110, 0, "Subir un nivel");
    if (browser->mode == BROWSE) {
        explorer_button(surface, 10, 160, 110, 0, "USB");
        explorer_button(surface, 10, 190, 110, 0, "Eliminar");
    }
    if (browser->mode == DELETE_ENTRY) {
        browser_confirm_delete(browser, surface);
    } else if (browser->mode != BROWSE) {
        surface_text(surface, 149, 78,
            browser_title(browser->mode), 2, TEXT);
        surface_fill(surface, 146, 106, w - 168, 28, 0x263d51);
        text_edit_line(surface, 156, 113, (w - 180) / 12, 2, &browser->edit, browser->name, TEXT);
        surface_text(surface, 148, 153, "Enter confirma  /  Esc cancela", 1, DIM);
    } else {
        explorer_button(surface, 146, 61, 90, 0, "+ Nueva nota");
        explorer_button(surface, 248, 61, 110, 0, "+ Carpeta");
        explorer_button(surface, 366, 61, 93, 0, "Renombrar");
        explorer_button(surface, 470, 61, 88, 0, "Mover");
        surface_fill(surface, EXP_SIDEBAR, 94, w - EXP_SIDEBAR, 19, 0x283c4d);
        surface_text(surface, 160, 100, "Nombre", 1, AQUA);
        surface_text(surface, w - 154, 100, "Tipo", 1, AQUA);
        surface_text(surface, w - 56, 100, "Bytes", 1, AQUA);
        int visible = wide_rows(h), row = browser_top(browser->selected, visible);
        struct ramfs_info info;
        for (int i = 0; i < visible && browser_file_at(browser, row + i, &info); i++) {
            int y = EXP_ROW + i * EXP_ROW_HEIGHT;
            uint32_t background = row + i == browser->selected ? 0x28556a :
                (i % 2 ? 0x1b2937 : 0x18222f);
            surface_fill(surface, EXP_SIDEBAR, y, w - EXP_SIDEBAR, EXP_ROW_HEIGHT, background);
            entry_icon(surface, 146, y + 3, info.directory);
            const char* name = browser->recent ? info.name :
                info.name + (*browser->path ? strlen(browser->path) + 1 : 0);
            surface_text(surface, 160, y + 5, name, 1, TEXT);
            surface_text(surface, w - 154, y + 5, info.directory ? "Carpeta" : "Archivo", 1, DIM);
            if (!info.directory) draw_number(surface, w - 56, y + 5, info.size);
            else surface_text(surface, w - 56, y + 5, "-", 1, DIM);
        }
        if (!browser_count(browser)) surface_text(surface, 148, 125, "No hay archivos", 1, DIM);
    }
    surface_fill(surface, 0, h - EXP_FOOTER, w, EXP_FOOTER, 0x243648);
    draw_number(surface, 14, h - 15, browser_count(browser));
    surface_text(surface, 35, h - 15, "entradas", 1, TEXT);
    surface_text(surface, 146, h - 15,
        browser->status ? browser->status : "Clic selecciona  /  Enter abre  /  Supr elimina", 1, DIM);
}

void browser_draw(struct desktop_browser* browser, struct surface surface)
{
    if (browser->mode == BROWSE_USB) { desktop_usb_draw(&browser->usb, surface); return; }
    if (surface.width >= 400) { browser_wide(browser, surface); return; }
    surface_fill(surface, 0, 0, surface.width, surface.height, 0x18222f);
    if (browser->mode == DELETE_ENTRY) {
        browser_confirm_delete(browser, surface);
    } else if (browser->mode != BROWSE) {
        surface_text(surface, 4, 8,
            browser_title(browser->mode), 1, AQUA);
        surface_fill(surface, 2, 21, surface.width - 4, 14, 0x263d51);
        text_edit_line(surface, 4, 25, (surface.width - 8) / 6, 1, &browser->edit, browser->name, TEXT);
        surface_text(surface, 4, 46, "Enter confirma / Esc cancela", 1, DIM);
    } else {
        surface_fill(surface, 0, 0, surface.width, 14, 0x223a49);
        surface_text(surface, 4, 4,
            browser->recent ? "Archivos recientes" : *browser->path ? browser->path : "RAMFS / raiz", 1, AQUA);
        surface_fill(surface, surface.width - 30, 0, 30, 14, 0x304854);
        surface_text(surface, surface.width - 24, 4, "USB", 1, TEXT);
        int row = browser_top(browser->selected, FILE_ROWS);
        struct ramfs_info info;
        for (int i = 0; i < FILE_ROWS && browser_file_at(browser, row+i, &info); i++) {
            if (row+i == browser->selected) surface_fill(surface, 1, 15+i*10, surface.width-2, 10, 0x28556a);
            const char* name = info.name;
            if (!browser->recent && *browser->path) name += strlen(browser->path) + 1;
            entry_icon(surface, 4, 15+i*10, info.directory);
            surface_text(surface, 18, 16+i*10, name, 1, TEXT);
        }
        if (!browser_count(browser)) surface_text(surface, 4, 20, "No hay archivos", 1, DIM);
        static const int positions[] = {2, 43, 91, 136, 188};
        static const char* const labels[] = {"Nueva", "Carpeta", "Recient", "Eliminar"};
        for (int i = 0; i < 4; ++i) {
            surface_fill(surface, positions[i], 108, positions[i + 1] - positions[i] - 1, 14, 0x284654);
            surface_text(surface, positions[i] + 1, 112, labels[i], 1, TEXT);
        }
    }
    surface_text(surface, 4, 126, browser->status ? browser->status : "Enter abre | Supr elimina", 1, DIM);
}

static void draw_number(struct surface surface, int x, int y, uint32_t number)
{
    char digits[11];
    unsigned cursor = sizeof(digits) - 1;
    digits[cursor] = 0;
    do {
        digits[--cursor] = '0' + number % 10;
        number /= 10;
    } while (number);
    surface_text(surface, x, y, digits + cursor, 1, TEXT);
}

void monitor_draw(struct surface surface, int offset, uint32_t brick_frames,
                  uint32_t snake_frames, uint32_t flap_frames)
{
    surface_text(surface, 4, 5, "PID  PROGRAMA  ESTADO   TURNOS", 1, AQUA);
    enum { VISIBLE = 6 };
    struct process_summary queued[PROCESS_SUMMARY_SLOTS];
    int count = 0;
    for (size_t slot = 0; slot < PROCESS_SUMMARY_SLOTS; ++slot) {
        struct process_summary p;
        if (process_summary_at(slot, &p)) queued[count++] = p;
    }
    int max = count > VISIBLE ? count - VISIBLE : 0;
    if (offset > max) offset = max;
    for (int row = 0; row < VISIBLE && offset + row < count; ++row) {
        const struct process_summary* p = &queued[offset + row];
        int y = 16 + row * 10;
        draw_number(surface, 4, y, p->pid);
        surface_text(surface, 34, y, p->name, 1, p->application ? AQUA : TEXT);
        surface_text(surface, 92, y, p->state, 1, TEXT);
        draw_number(surface, 150, y, p->turns);
    }
    if (!count) surface_text(surface, 4, 16, "Sin procesos registrados", 1, DIM);
    surface_text(surface, 4, 75, "TERM y Ajustes: escritorio", 1, DIM);
    surface_fill(surface, 4, 83, 180, 1, 0x284654);
    surface_text(surface, 4, 88, "CUADROS | ARRIBA/ABAJO: PID", 1, AQUA);
    surface_text(surface, 4, 100, "BRICK", 1, TEXT);
    surface_text(surface, 4, 112, "SNAKE", 1, TEXT);
    if (brick_frames) draw_number(surface, 64, 100, brick_frames);
    else surface_text(surface, 64, 100, "Cerrado", 1, DIM);
    surface_text(surface, 4, 124, "FLAP", 1, TEXT);
    if (flap_frames) draw_number(surface, 64, 124, flap_frames);
    else surface_text(surface, 64, 124, "Cerrado", 1, DIM);
    if (snake_frames) draw_number(surface, 64, 112, snake_frames);
    else surface_text(surface, 64, 112, "Cerrado", 1, DIM);
}

void monitor_details(struct surface s, int offset)
{
    surface_fill(s, 0, 0, s.width, s.height, 0x0a0e14);
    surface_text(s, 12, 8, "Procesos del kernel", 2, TEXT);
    static const int columns[] = {12, 64, 116, 224, 290, 349, 408};
    static const char* const titles[] = {"PID", "PPID", "Programa", "Estado", "Hilos", "Ticks", "Turnos"};
    for (unsigned i = 0; i < sizeof(columns) / sizeof(*columns); ++i)
        surface_text(s, columns[i], 36, titles[i], 1, AQUA);
    unsigned row = 0;
    for (size_t i = 0; i < PROCESS_SUMMARY_SLOTS; ++i) {
        struct process_summary p;
        if (!process_summary_at(i, &p)) continue;
        int y = 52 + row++ * 17;
        if ((int)i == offset) surface_fill(s, 5, y - 3, s.width - 10, 14, 0x203749);
        draw_number(s, columns[0], y, p.pid);
        draw_number(s, columns[1], y, p.ppid);
        surface_text(s, columns[2], y, p.name, 1, TEXT);
        surface_text(s, columns[3], y, p.state, 1, TEXT);
        draw_number(s, columns[4], y, p.threads);
        draw_number(s, columns[5], y, p.ticks);
        draw_number(s, columns[6], y, p.turns);
    }
    if (!row) surface_text(s, 12, 52, "Sin procesos registrados", 1, DIM);
}
