#ifndef MINIOS_TEXT_EDIT_H
#define MINIOS_TEXT_EDIT_H

#include "framebuffer.h"
#include "ramfs.h"

enum { EDIT_STEPS = 8 };
enum text_result { TEXT_IGNORED, TEXT_HANDLED, TEXT_CHANGED, TEXT_LIMIT, TEXT_MULTILINE };
struct text_snapshot {
    char data[RAMFS_DATA_MAX + 1];
    uint16_t length, cursor, anchor;
};
struct text_edit {
    unsigned length, cursor, anchor, lost;
    unsigned used, position;
    struct text_snapshot past[EDIT_STEPS + 1];
};

void text_edit_reset(struct text_edit* edit, unsigned length);
void text_edit_select_all(struct text_edit* edit);
int text_edit_selected(const struct text_edit* edit, unsigned position);
void text_clipboard_copy(const char* data, size_t size);
enum text_result text_edit_key(struct text_edit* edit, char* data, unsigned limit,
                               int key, int multiline);
void text_edit_line(struct surface surface, int x, int y, unsigned columns, unsigned scale,
                    const struct text_edit* edit, const char* data, uint32_t color);

#endif
