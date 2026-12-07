#ifndef MINIOS_RAMFS_H
#define MINIOS_RAMFS_H
#include "types.h"
#define RAMFS_V1_FILES 16
#define RAMFS_V1_DATA_MAX 256
#define RAMFS_MAX_FILES 24
#define RAMFS_NAME_MAX 31
#define RAMFS_DATA_MAX 480
enum ramfs_result {
    RAMFS_OK = 0, RAMFS_INVALID = -1, RAMFS_EXISTS = -2,
    RAMFS_NOT_FOUND = -3, RAMFS_FULL = -4, RAMFS_TOO_LARGE = -5, RAMFS_NOT_EMPTY = -6, RAMFS_IO = -7
};
struct ramfs_info { char name[RAMFS_NAME_MAX + 1]; size_t size; int directory; };
/* Las rutas relativas se almacenan en una tabla acotada. Inicializar una sola vez.
 * No es seguro para acceso concurrente ni desde IRQ. */
void ramfs_init(void);
/* Elegir el formato al montar un volumen, antes de restaurar los archivos. */
void ramfs_set_wide(int wide);
size_t ramfs_entries_limit(void);
size_t ramfs_data_limit(void);
int ramfs_name_valid(const char* name);
size_t ramfs_parent_length(const char* name);
int ramfs_create(const char* name);
int ramfs_mkdir(const char* name);
int ramfs_write(const char* name, const void* data, size_t size);
int ramfs_append(const char* name, const void* data, size_t size);
int ramfs_read(const char* name, void* buffer, size_t capacity, size_t* size);
int ramfs_remove(const char* name);
int ramfs_remove_tree(const char* name);
int ramfs_move(const char* source, const char* destination);
/* Reescribe una referencia a una entrada movida o a uno de sus hijos. */
void ramfs_rebase_path(char path[RAMFS_NAME_MAX + 1], const char* source, const char* destination);
int ramfs_stat(size_t slot, struct ramfs_info* info);
int ramfs_commands_init(void);
#endif
