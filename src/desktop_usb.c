#include "desktop_usb.h"
#include "keyboard.h"
#include "string.h"

#define TEXT 0xe7e8df
#define ACCENT 0x86dbc3
enum { ROW = 10, TOP = 19, BOTTOM = 38, CELL = 6 };

void desktop_usb_refresh(struct desktop_usb* usb)
{
    usb->reading = usb->selected = usb->scroll = 0;
    usb->message = usb_files_list(usb->files, DESKTOP_USB_FILES, &usb->count, &usb->more);
}

static unsigned first_row(const struct desktop_usb* usb)
{
    return usb->selected < usb->visible ? 0 : usb->selected - usb->visible + 1;
}

static void open_text(struct desktop_usb* usb)
{
    if (usb->selected >= usb->count) return;
    usb->message = usb_file_read(usb->files[usb->selected].name, usb->preview,
                                 sizeof(usb->preview), &usb->size);
    usb->reading = usb->message == 0;
    usb->scroll = 0;
}

static void copy_note(struct desktop_usb* usb)
{
    usb->message = usb_file_copy(usb->files[usb->selected].name, usb->preview, usb->size);
    if (!usb->message) usb->message = "Copiado a RAMFS";
}

void desktop_usb_key(struct desktop_usb* usb, int key)
{
    if (usb->reading) {
        int next = usb->scroll;
        if (key == KEY_PAGE_UP) next -= (int)usb->page_rows;
        if (key == KEY_PAGE_DOWN) next += usb->page_rows;
        if (key == KEY_UP) --next;
        if (key == KEY_DOWN) ++next;
        if (key == KEY_HOME) next = 0;
        if (key == KEY_END) next = usb->scroll_limit;
        if (next < 0) next = 0;
        if ((unsigned)next > usb->scroll_limit) next = usb->scroll_limit;
        usb->scroll = next;
    } else {
        if (key == KEY_UP && usb->selected) --usb->selected;
        if (key == KEY_DOWN && usb->selected + 1 < usb->count) ++usb->selected;
        if (key == '\n') open_text(usb);
    }
}

static void button(struct surface s, int x, int y, int width, const char* label)
{
    surface_fill(s, x, y, width, 14, 0x304854);
    surface_text(s, x + 4, y + 4, label, 1, TEXT);
}

static unsigned read_row(const struct desktop_usb* usb, unsigned at, unsigned cols, char* row)
{
    unsigned count = 0;
    while (at < usb->size && count < cols) {
        int c = usb->preview[at++];
        if (c == '\r' && at < usb->size && usb->preview[at] == '\n') ++at;
        if (c == '\r' || c == '\n') break;
        row[count++] = c == '\t' ? ' ' : c;
    }
    row[count] = 0;
    return at;
}

static void draw_preview(struct desktop_usb* usb, struct surface s)
{
    unsigned cols = (s.width - 10) / CELL;
    unsigned rows = 0;
    char line[FB_WIDTH / CELL + 1];
    for (unsigned at = 0; at < usb->size; ++rows) at = read_row(usb, at, cols, line);
    usb->page_rows = usb->visible;
    usb->scroll_limit = rows > usb->visible ? rows - usb->visible : 0;
    if (usb->scroll > usb->scroll_limit) usb->scroll = usb->scroll_limit;
    unsigned index = 0;
    for (unsigned at = 0; at < usb->size && index < usb->scroll + usb->visible; ++index) {
        at = read_row(usb, at, cols, line);
        if (index >= usb->scroll)
            surface_text(s, 4, TOP + (index - usb->scroll) * ROW, line, 1, TEXT);
    }
    if (!usb->size) surface_text(s, 4, TOP, "Archivo vacio", 1, ACCENT);
}

void desktop_usb_draw(struct desktop_usb* usb, struct surface target)
{
    int controls = target.height - 33;
    usb->visible = (target.height - TOP - BOTTOM) / ROW;
    surface_fill(target, 0, 0, target.width, target.height, 0x18222f);
    surface_fill(target, 0, 0, target.width, 14, 0x223a49);
    surface_text(target, 4, 4, usb->reading ? usb->files[usb->selected].name : "USB / FAT12 solo lectura", 1, ACCENT);
    button(target, 4, controls, 52, "Volver");
    if (usb->reading) {
        draw_preview(usb, target);
        button(target, 61, controls, 91, "Copiar RAMFS");
    } else {
        unsigned start = first_row(usb);
        for (unsigned row = 0; row < usb->visible && start + row < usb->count; ++row) {
            unsigned n = start + row;
            int y = TOP + row * ROW;
            if (n == usb->selected) surface_fill(target, 2, y - 1, target.width - 4, ROW, 0x28556a);
            surface_text(target, 6, y, usb->files[n].name, 1, TEXT);
        }
        if (!usb->count) surface_text(target, 4, TOP, "Sin textos USB disponibles", 1, ACCENT);
        button(target, 61, controls, 77, "Actualizar");
    }
    const char* status = usb->message;
    if (!status) status = usb->reading ? "RePag/AvPag: desplazar" :
                          usb->more ? "Listado limitado a 24 archivos" : "Enter o clic abre un TXT";
    surface_text(target, 4, target.height - 13, status, 1, ACCENT);
}

int desktop_usb_click(struct desktop_usb* usb, int width, int height, int x, int y)
{
    if (x < 0 || x >= width) return 1;
    if (y >= height - 33 && y < height - 19) {
        if (x >= 4 && x < 56) {
            if (!usb->reading) return 0;
            usb->reading = 0;
            usb->message = 0;
        } else if (x >= 61 && x < (usb->reading ? 152 : 138)) {
            if (usb->reading) copy_note(usb);
            else desktop_usb_refresh(usb);
        }
    } else if (!usb->reading && y >= TOP && (unsigned)(y - TOP) / ROW < usb->visible) {
        unsigned selected = first_row(usb) + (y - TOP) / ROW;
        if (selected < usb->count) {
            usb->selected = selected;
            open_text(usb);
        }
    }
    return 1;
}
