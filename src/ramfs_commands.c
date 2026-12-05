#include "ramfs.h"
#include "ramfs_disk.h"
#include "shell.h"
#include "console.h"
#include "desktop.h"
#include "string.h"

static void report(int result)
{
    switch (result) {
    case RAMFS_OK: console_line("OK"); break;
    case RAMFS_INVALID: console_line("ERROR: nombre o argumentos invalidos"); break;
    case RAMFS_EXISTS: console_line("ERROR: el archivo ya existe"); break;
    case RAMFS_NOT_FOUND: console_line("ERROR: archivo no encontrado"); break;
    case RAMFS_IO: console_line("ERROR: fallo de disco. Consulta diskinfo"); break;
    case RAMFS_NOT_EMPTY: console_line("ERROR: carpeta no vacia"); break;
    case RAMFS_FULL: console_line("ERROR: RAMFS lleno"); break;
    case RAMFS_TOO_LARGE: console_line("ERROR: capacidad insuficiente"); break;
    default: console_line("ERROR: RAMFS"); break;
    }
}
static void decimal(size_t n)
{
    char digits[11]; size_t i = 0;
    do { digits[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) console_putc(digits[--i]);
}
/* Extrae exactamente un nombre, permitiendo solo separadores al final.
 * La validez del nombre sigue siendo responsabilidad de la API RAMFS. */
static int single_name(const char* args, char* name, const char* usage)
{
    size_t length = 0;
    while (*args == ' ' || *args == '\t') args++;
    while (*args && *args != ' ' && *args != '\t') {
        if (length == RAMFS_NAME_MAX) { report(RAMFS_INVALID); return 0; }
        name[length++] = *args++;
    }
    name[length] = 0;
    while (*args == ' ' || *args == '\t') args++;
    if (!length || *args) { console_line(usage); return 0; }
    return 1;
}
static int no_arguments(const char* args)
{
    while (*args == ' ' || *args == '\t') args++;
    return !*args;
}
static void list(const char* args)
{
    if (!no_arguments(args)) { console_line("Uso: ls"); return; }
    size_t count = 0;
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++) {
        struct ramfs_info info;
        if (ramfs_stat(i, &info) == RAMFS_OK) {
            console_write(info.name); console_write("  "); decimal(info.size);
            console_line(" bytes"); count++;
        }
    }
    if (!count) console_line("RAMFS vacio");
}
static void fsinfo(const char* args)
{
    if (!no_arguments(args)) { console_line("Uso: fsinfo"); return; }
    size_t count = 0, bytes = 0;
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++) {
        struct ramfs_info info;
        if (ramfs_stat(i, &info) == RAMFS_OK) {
            count++;
            bytes += info.size;
        }
    }
    console_write("Archivos: "); decimal(count);
    console_write(" de "); decimal(ramfs_entries_limit()); console_putc('\n');
    console_write("Espacios de archivo libres: ");
    decimal(ramfs_entries_limit() - count); console_putc('\n');
    console_write("Contenido almacenado: "); decimal(bytes); console_line(" bytes");
    console_write("Capacidad por archivo: "); decimal(ramfs_data_limit()); console_line(" bytes");
    console_line(ramfs_disk_available() ?
        "Disco virtual disponible: usa syncfs para conservar los cambios." :
        "Almacenamiento temporal: se pierde al reiniciar");
}
static void create(const char* args)
{
    char name[RAMFS_NAME_MAX + 1];
    if (single_name(args, name, "Uso: touch nombre")) report(ramfs_create(name));
}
static void remove_file(const char* args)
{
    char name[RAMFS_NAME_MAX + 1];
    if (single_name(args, name, "Uso: rm nombre")) report(ramfs_remove(name));
}
static void read_file(const char* args)
{
    char name[RAMFS_NAME_MAX + 1];
    if (!single_name(args, name, "Uso: cat nombre")) return;
    char buffer[RAMFS_DATA_MAX]; size_t size;
    int result = ramfs_read(name, buffer, sizeof(buffer), &size);
    if (result != RAMFS_OK) { report(result); return; }
    for (size_t i = 0; i < size; i++) console_putc(buffer[i]);
    console_putc('\n');
}
static void store_file(const char* args, int append)
{
    char name[RAMFS_NAME_MAX + 1]; size_t length = 0;
    while (args[length] && args[length] != ' ' && args[length] != '\t') {
        if (length == RAMFS_NAME_MAX) { report(RAMFS_INVALID); return; }
        name[length] = args[length]; length++;
    }
    name[length] = 0;
    if (!length) { console_line(append ? "Uso: append nombre [texto]" : "Uso: write nombre [texto]"); return; }
    const char* data = args + length;
    while (*data == ' ' || *data == '\t') data++;
    report(append ? ramfs_append(name, data, strlen(data))
                  : ramfs_write(name, data, strlen(data)));
}
static void write_file(const char* args) { store_file(args, 0); }
static void append_file(const char* args) { store_file(args, 1); }
static void make_directory(const char* args)
{
    char name[RAMFS_NAME_MAX + 1];
    if (single_name(args, name, "Uso: mkdir carpeta"))
        report(ramfs_mkdir(name));
}
static void move_file(const char* args)
{
    char source[RAMFS_NAME_MAX + 1], destination[RAMFS_NAME_MAX + 1];
    size_t length = 0;
    while (args[length] && args[length] != ' ' && args[length] != '\t') {
        if (length == RAMFS_NAME_MAX) { report(RAMFS_INVALID); return; }
        source[length] = args[length];
        length++;
    }
    source[length] = 0;
    if (!length || !single_name(args + length, destination, "Uso: mv origen destino")) return;
    report(desktop_move_file(source, destination));
}

int ramfs_commands_init(void)
{
    static const struct shell_command commands[] = {
        {"mkdir", "crea una carpeta en RAMFS: mkdir ruta", make_directory},
        {"ls", "lista archivos en RAM", list},
        {"fsinfo", "muestra uso y limites del RAMFS", fsinfo},
        {"touch", "crea archivo vacio: touch nombre", create},
        {"write", "reemplaza contenido: write nombre [texto]", write_file},
        {"append", "agrega al final: append nombre [texto]", append_file},
        {"cat", "lee un archivo: cat nombre", read_file},
        {"mv", "renombra o mueve una entrada: mv origen destino", move_file},
        {"rm", "elimina un archivo: rm nombre", remove_file},
    };
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++) {
        int result = shell_register_command(&commands[i]);
        if (result != SHELL_REGISTER_OK) return result;
    }
    return SHELL_REGISTER_OK;
}
