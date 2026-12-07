#include "text_edit.h"
#include "keyboard.h"
#include "string.h"

static char clipboard[RAMFS_DATA_MAX];
static size_t clipboard_size;

void text_clipboard_copy(const char* data, size_t size)
{
    if (!size || size > sizeof(clipboard)) return;
    memcpy(clipboard, data, size);
    clipboard_size = size;
}

void text_edit_reset(struct text_edit* edit, unsigned length)
{
    edit->length = edit->cursor = edit->anchor = length;
    edit->lost = edit->used = edit->position = 0;
}

void text_edit_select_all(struct text_edit* edit)
{
    edit->anchor = 0;
    edit->cursor = edit->length;
    edit->lost = 0;
}

int text_edit_selected(const struct text_edit* edit, unsigned position)
{
    unsigned lo = edit->cursor < edit->anchor ? edit->cursor : edit->anchor;
    unsigned hi = edit->cursor > edit->anchor ? edit->cursor : edit->anchor;
    return position >= lo && position < hi;
}

static void snapshot(struct text_snapshot* slot, const struct text_edit* edit, const char* data)
{
    slot->length = edit->length;
    slot->cursor = edit->cursor;
    slot->anchor = edit->anchor;
    memcpy(slot->data, data, edit->length + 1);
}

static void save_change(struct text_edit* edit, const char* data)
{
    snapshot(&edit->past[edit->position], edit, data);
    if (edit->position == EDIT_STEPS) {
        for (unsigned i = 0; i < EDIT_STEPS; ++i) edit->past[i] = edit->past[i + 1];
        --edit->position;
    }
    edit->used = ++edit->position;
}

static enum text_result restore(struct text_edit* edit, char* data, int forward)
{
    if ((forward && edit->position == edit->used) || (!forward && !edit->position))
        return TEXT_HANDLED;
    snapshot(&edit->past[edit->position], edit, data);
    if (forward) ++edit->position;
    else --edit->position;
    const struct text_snapshot* slot = &edit->past[edit->position];
    edit->length = slot->length;
    edit->cursor = slot->cursor;
    edit->anchor = slot->anchor;
    edit->lost = 0;
    memcpy(data, slot->data, edit->length + 1);
    return TEXT_CHANGED;
}

enum text_result text_edit_key(struct text_edit* edit, char* data, unsigned limit,
                               int key, int multiline)
{
    unsigned lo = edit->cursor < edit->anchor ? edit->cursor : edit->anchor;
    unsigned hi = edit->cursor > edit->anchor ? edit->cursor : edit->anchor;
    int selection = lo != hi;
    switch (key) {
    case KEY_LEFT: case KEY_SELECT_LEFT:
        edit->cursor = key == KEY_LEFT && selection ? lo : edit->cursor ? edit->cursor - 1 : 0;
        if (key == KEY_LEFT) edit->anchor = edit->cursor;
        return TEXT_HANDLED;
    case KEY_RIGHT: case KEY_SELECT_RIGHT:
        edit->cursor = key == KEY_RIGHT && selection ? hi : edit->cursor + (edit->cursor < edit->length);
        if (key == KEY_RIGHT) edit->anchor = edit->cursor;
        return TEXT_HANDLED;
    case KEY_HOME: case KEY_END:
        edit->anchor = edit->cursor = key == KEY_HOME ? 0 : edit->length;
        return TEXT_HANDLED;
    case KEY_SELECT_HOME:
        while (edit->cursor && data[edit->cursor - 1] != '\n') --edit->cursor;
        return TEXT_HANDLED;
    case KEY_SELECT_END:
        while (edit->cursor < edit->length && data[edit->cursor] != '\n') ++edit->cursor;
        return TEXT_HANDLED;
    case KEY_SELECT_ALL:
        text_edit_select_all(edit);
        return TEXT_HANDLED;
    case KEY_COPY:
        text_clipboard_copy(data + lo, hi - lo);
        return TEXT_HANDLED;
    case KEY_UNDO: case KEY_REDO:
        return restore(edit, data, key == KEY_REDO);
    default:
        break;
    }

    const char* insertion = 0;
    unsigned count = 0;
    char typed = (char)key;
    if (key == KEY_CUT) {
        if (!selection) return TEXT_HANDLED;
        text_clipboard_copy(data + lo, hi - lo);
    } else if (key == '\b' || key == KEY_DELETE) {
        if (edit->lost && key == '\b') {
            --edit->lost;
            return TEXT_HANDLED;
        }
        if (!selection) {
            if (key == '\b' && lo) --lo;
            else if (key == KEY_DELETE && hi < edit->length) ++hi;
            else return TEXT_HANDLED;
        }
    } else if (key == KEY_PASTE) {
        if (!clipboard_size) return TEXT_HANDLED;
        insertion = clipboard;
        count = clipboard_size;
        if (!multiline)
            for (unsigned i = 0; i < count; ++i)
                if ((unsigned char)insertion[i] < 32) return TEXT_MULTILINE;
    } else if ((key >= 32 && key <= 126) || (multiline && key == '\n')) {
        insertion = &typed;
        count = 1;
    } else return TEXT_IGNORED;

    unsigned size = edit->length - (hi - lo) + count;
    if (size > limit || (edit->lost && insertion && !selection)) {
        if (edit->lost < 0xffffu) ++edit->lost;
        return TEXT_LIMIT;
    }
    save_change(edit, data);
    unsigned tail = edit->length - hi + 1;
    if (lo + count > hi) {
        while (tail) { --tail; data[lo + count + tail] = data[hi + tail]; }
    } else {
        for (unsigned i = 0; i < tail; ++i) data[lo + count + i] = data[hi + i];
    }
    if (count) memcpy(data + lo, insertion, count);
    edit->length = size;
    edit->cursor = edit->anchor = lo + count;
    edit->lost = 0;
    return TEXT_CHANGED;
}

void text_edit_line(struct surface surface, int x, int y, unsigned columns, unsigned scale,
                    const struct text_edit* edit, const char* data, uint32_t color)
{
    if (!columns) return;
    unsigned start = edit->cursor >= columns ? edit->cursor - columns + 1 : 0;
    for (unsigned i = start; i < edit->length && i - start < columns; ++i) {
        int left = x + (i - start) * 6 * scale;
        if (text_edit_selected(edit, i))
            surface_fill(surface, left, y - 1, 6 * scale, 9 * scale, 0x42627c);
        char letter[] = {data[i], 0};
        surface_text(surface, left, y, letter, scale, color);
    }
    surface_fill(surface, x + (edit->cursor - start) * 6 * scale,
                 y + 8 * scale, 5 * scale, 1, 0x86dbc3);
}
