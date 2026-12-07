#ifndef MINIOS_DESKTOP_TOOLS_H
#define MINIOS_DESKTOP_TOOLS_H
#include "framebuffer.h"
#include "shell.h"
#include "ramfs.h"
#include "text_edit.h"
#include "desktop_usb.h"
#include "process.h"

#define TERM_SCROLLBACK_BYTES 8192u
#define FILE_ROWS 9

struct desktop_terminal {
    char output[TERM_SCROLLBACK_BYTES];
    char input[SHELL_MAX_LINE], history_draft[SHELL_MAX_LINE];
    size_t history_offset;
    unsigned output_start, output_size, view_offset, scroll_limit, page_rows;
    unsigned output_cursor, output_anchor;
    struct text_edit edit;
    uint32_t pinky_pid;
    int live, live_offset, live_limit, live_rows, live_top, live_rail;
    uint32_t live_sample_tick;
    struct { uint32_t pid, ticks; int cpu; } live_sample[PROCESS_SUMMARY_SLOTS];
    int live_sample_valid;
};

void terminal_key(struct desktop_terminal* term, int key);
void terminal_scroll(struct desktop_terminal* term, int rows);
void terminal_draw(struct desktop_terminal* term, struct surface surface);
int terminal_live_exit(struct desktop_terminal* term, int width, int x, int y);
int terminal_select(struct desktop_terminal* term, int width, int x, int y, int begin);
/* Devuelve 1 cuando el puntero toma la barra. Arrastrar acepta y fuera de ella. */
int terminal_scrollbar(struct desktop_terminal* term, int width, int x, int y);
void terminal_drag_scroll(struct desktop_terminal* term, int y);
enum browser_mode { BROWSE, BROWSE_USB, NEW_NOTE, NEW_FOLDER, RENAME_ENTRY, MOVE_ENTRY, DELETE_ENTRY };
struct desktop_browser {
    char path[RAMFS_NAME_MAX + 1], name[RAMFS_NAME_MAX + 1], source[RAMFS_NAME_MAX + 1];
    int selected, recent, clicked, source_directory;
    struct text_edit edit;
    enum browser_mode mode;
    struct desktop_usb usb;
    const char* status;
};
int browser_count(const struct desktop_browser* browser);
int browser_file_at(const struct desktop_browser* browser, int row, struct ramfs_info* info);
void browser_draw(struct desktop_browser* browser, struct surface surface);
/* Devuelve el indice de una entrada o -1 si el clic fue un control. */
int browser_click(struct desktop_browser* browser, int width, int height, int x, int y);
void browser_remember(const char* path);
void browser_rebase_recent(const char* source, const char* destination);
void browser_key(struct desktop_browser* browser, int key);
void monitor_details(struct surface surface, int offset);
void monitor_draw(struct surface surface, int offset, uint32_t brick_frames, uint32_t snake_frames, uint32_t flap_frames);
#endif
