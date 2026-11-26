/* Editor por lineas: borrador privado y guardado explicito en RAMFS. */
#include "editor.h"
#include "ramfs.h"
#include "console.h"
#include "keyboard.h"
#include "string.h"

static char draft[RAMFS_DATA_MAX + 1];
static char input[RAMFS_DATA_MAX + 1];

static void show(size_t size)
{
    console_line("--- borrador ---");
    for (size_t i = 0; i < size; i++) console_putc(draft[i]);
    if (size && draft[size - 1] != '\n') console_putc('\n');
    console_line("--- fin ---");
}

static int read_line(void)
{
    size_t used = 0;
    int overflow = 0;
    console_write("edit> ");
    for (;;) {
        int c = keyboard_getchar();
        if (c < 0) continue;
        if (c == '\n') {
            console_putc('\n');
            input[used] = 0;
            if (overflow) {
                console_line("ERROR: linea demasiado larga; no se agrego.");
                return 0;
            }
            return 1;
        }
        if (overflow) continue;
        if (c == '\b') {
            if (used) { used--; console_backspace(); }
        } else if (c >= 32 && c <= 126) {
            if (used < RAMFS_DATA_MAX) {
                input[used++] = (char)c;
                console_putc((char)c);
            } else overflow = 1;
        }
    }
}

void editor_command(const char* args)
{
    char name[RAMFS_NAME_MAX + 1];
    size_t n = 0, size = 0;
    while (*args == ' ' || *args == '\t') args++;
    while (*args && *args != ' ' && *args != '\t') {
        if (n == RAMFS_NAME_MAX) {
            console_line("ERROR: nombre demasiado largo."); return;
        }
        name[n++] = *args++;
    }
    name[n] = 0;
    while (*args == ' ' || *args == '\t') args++;
    if (!n || *args) { console_line("Uso: edit nombre"); return; }
    int result = ramfs_read(name, draft, RAMFS_DATA_MAX, &size);
    int exists = result == RAMFS_OK;
    if (result != RAMFS_OK && result != RAMFS_NOT_FOUND) {
        console_line("ERROR: nombre de archivo invalido."); return;
    }
    if (!exists) size = 0;
    draft[size] = 0;
    console_line("Editor RAMFS: maximo 256 bytes. Las lineas se agregan al final.");
    console_line(".save guarda | .cancel sale | .show muestra | .clear vacia");
    console_line(".undo elimina la ultima linea | .. permite escribir un punto inicial");
    show(size);
    for (;;) {
        if (!read_line()) continue;
        if (strcmp(input, ".cancel") == 0) {
            console_line("Edicion cancelada; archivo sin cambios."); return;
        }
        if (strcmp(input, ".show") == 0) { show(size); continue; }
        if (strcmp(input, ".clear") == 0) {
            size = 0; draft[0] = 0;
            console_line("Borrador vacio; usa .save para confirmar."); continue;
        }
        if (strcmp(input, ".undo") == 0) {
            if (size && draft[size - 1] == '\n') size--;
            while (size && draft[size - 1] != '\n') size--;
            draft[size] = 0;
            console_line("Ultima linea eliminada del borrador."); continue;
        }
        if (strcmp(input, ".save") == 0) {
            if (!exists) {
                result = ramfs_create(name);
                if (result != RAMFS_OK) {
                    console_line("ERROR: no hay espacio para crear el archivo; borrador conservado.");
                    continue;
                }
            }
            result = ramfs_write(name, draft, size);
            if (result != RAMFS_OK) {
                if (!exists) ramfs_remove(name);
                console_line("ERROR: no se guardo; borrador conservado."); continue;
            }
            console_line("OK: archivo guardado en RAM."); return;
        }
        const char* text = input;
        if (input[0] == '.' && input[1] == '.') text++;
        else if (input[0] == '.') {
            console_line("ERROR: orden del editor desconocida; usa .. para un punto literal.");
            continue;
        }
        size_t length = strlen(text);
        size_t separator = size && draft[size - 1] != '\n' ? 1 : 0;
        /* Cada linea incluye LF. Comprobar antes de tocar el borrador. */
        if (length + separator + 1 > RAMFS_DATA_MAX - size) {
            console_line("ERROR: supera 256 bytes; linea descartada, borrador sin cambios.");
            continue;
        }
        if (separator) draft[size++] = '\n';
        memcpy(draft + size, text, length);
        size += length;
        draft[size++] = '\n';
        draft[size] = 0;
    }
}
