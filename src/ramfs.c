#include "ramfs.h"
#include "string.h"

static struct ramfs_file {
    int used, directory;
    char name[RAMFS_NAME_MAX + 1];
    size_t size;
    uint8_t data[RAMFS_DATA_MAX];
} files[RAMFS_MAX_FILES];

int ramfs_name_valid(const char* name)
{
    if (!name) return 0;
    size_t start = 0;
    for (size_t i = 0; i <= RAMFS_NAME_MAX; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!c || c == '/') {
            size_t length = i - start;
            if (!length || (name[start] == '.' &&
                (length == 1 || (length == 2 && name[start + 1] == '.')))) return 0;
            if (!c) return 1;
            start = i + 1;
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
            return 0;
    }
    return 0;
}

size_t ramfs_parent_length(const char* name)
{
    size_t parent = 0;
    for (size_t i = 0; name[i]; i++) if (name[i] == '/') parent = i;
    return parent;
}
static int find(const char* name)
{
    for (size_t i = 0; i < ramfs_entries_limit(); i++)
        if (files[i].used && strcmp(files[i].name, name) == 0) return (int)i;
    return RAMFS_NOT_FOUND;
}
static int wide_volume;

size_t ramfs_entries_limit(void) { return wide_volume ? RAMFS_MAX_FILES : RAMFS_V1_FILES; }
size_t ramfs_data_limit(void) { return wide_volume ? RAMFS_DATA_MAX : RAMFS_V1_DATA_MAX; }
void ramfs_set_wide(int wide) { wide_volume = wide; }

void ramfs_init(void)
{
    wide_volume = 0;
    memset(files, 0, sizeof(files));
}
static int check_parent(const char* name)
{
    size_t length = ramfs_parent_length(name);
    if (length) {
        char parent[RAMFS_NAME_MAX + 1];
        memcpy(parent, name, length);
        parent[length] = 0;
        int slot = find(parent);
        if (slot < 0) return slot;
        if (!files[slot].directory) return RAMFS_INVALID;
    }
    return RAMFS_OK;
}

static int create(const char* name, int directory)
{
    if (!ramfs_name_valid(name)) return RAMFS_INVALID;
    if (find(name) >= 0) return RAMFS_EXISTS;
    int result = check_parent(name);
    if (result != RAMFS_OK) return result;
    for (size_t i = 0; i < ramfs_entries_limit(); i++) {
        if (!files[i].used) {
            memset(&files[i], 0, sizeof(files[i]));
            memcpy(files[i].name, name, strlen(name) + 1);
            files[i].used = 1;
            files[i].directory = directory;
            return RAMFS_OK;
        }
    }
    return RAMFS_FULL;
}

int ramfs_create(const char* name) { return create(name, 0); }
int ramfs_mkdir(const char* name) { return create(name, 1); }

int ramfs_write(const char* name, const void* data, size_t size)
{
    if (!ramfs_name_valid(name) || (!data && size)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (files[slot].directory) return RAMFS_INVALID;
    if (size > ramfs_data_limit()) return RAMFS_TOO_LARGE;
    if (size) memcpy(files[slot].data, data, size);
    if (size < RAMFS_DATA_MAX)
        memset(files[slot].data + size, 0, RAMFS_DATA_MAX - size);
    files[slot].size = size;
    return RAMFS_OK;
}
int ramfs_append(const char* name, const void* data, size_t size)
{
    if (!ramfs_name_valid(name) || (!data && size)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (files[slot].directory) return RAMFS_INVALID;
    /* Comparar con el espacio restante evita overflow y escrituras parciales. */
    if (size > ramfs_data_limit() - files[slot].size) return RAMFS_TOO_LARGE;
    if (size) memcpy(files[slot].data + files[slot].size, data, size);
    files[slot].size += size;
    return RAMFS_OK;
}
int ramfs_read(const char* name, void* buffer, size_t capacity, size_t* size)
{
    if (!ramfs_name_valid(name) || !size || (!buffer && capacity)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (files[slot].directory) return RAMFS_INVALID;
    *size = files[slot].size;
    if (capacity < *size) return RAMFS_TOO_LARGE;
    if (*size) memcpy(buffer, files[slot].data, *size);
    return RAMFS_OK;
}
int ramfs_remove(const char* name)
{
    if (!ramfs_name_valid(name)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (files[slot].directory) {
        size_t length = strlen(name);
        for (size_t i = 0; i < ramfs_entries_limit(); i++)
            if (files[i].used && files[i].name[length] == '/' &&
                !memcmp(files[i].name, name, length)) return RAMFS_NOT_EMPTY;
    }
    memset(&files[slot], 0, sizeof(files[slot]));
    return RAMFS_OK;
}
static int within(const char* path, const char* source, size_t length)
{
    return strlen(path) >= length && !memcmp(path, source, length) &&
           (path[length] == 0 || path[length] == '/');
}

int ramfs_remove_tree(const char* name)
{
    if (!ramfs_name_valid(name)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (!files[slot].directory) return ramfs_remove(name);
    size_t length = strlen(name);
    for (size_t i = 0; i < ramfs_entries_limit(); i++)
        if (files[i].used && within(files[i].name, name, length))
            memset(&files[i], 0, sizeof(files[i]));
    return RAMFS_OK;
}

void ramfs_rebase_path(char path[RAMFS_NAME_MAX + 1], const char* source, const char* destination)
{
    size_t old = strlen(source), next = strlen(destination);
    if (!within(path, source, old) || next + strlen(path + old) > RAMFS_NAME_MAX) return;
    char updated[RAMFS_NAME_MAX + 1];
    memcpy(updated, destination, next);
    memcpy(updated + next, path + old, strlen(path + old) + 1);
    memcpy(path, updated, strlen(updated) + 1);
}

int ramfs_move(const char* source, const char* destination)
{
    if (!ramfs_name_valid(source) || !ramfs_name_valid(destination)) return RAMFS_INVALID;
    int slot = find(source);
    if (slot < 0) return slot;
    if (!strcmp(source, destination)) return RAMFS_OK;
    if (find(destination) >= 0) return RAMFS_EXISTS;
    size_t old = strlen(source), next = strlen(destination);
    if (within(destination, source, old)) return RAMFS_INVALID;
    int parent = check_parent(destination);
    if (parent != RAMFS_OK) return parent;
    /* Validar toda la operación antes de actualizar una sola ruta. */
    for (size_t i = 0; i < ramfs_entries_limit(); ++i) {
        if (!files[i].used || !within(files[i].name, source, old)) continue;
        if (next + strlen(files[i].name + old) > RAMFS_NAME_MAX) return RAMFS_INVALID;
    }
    for (size_t i = 0; i < ramfs_entries_limit(); ++i)
        if (files[i].used) ramfs_rebase_path(files[i].name, source, destination);
    return RAMFS_OK;
}

int ramfs_stat(size_t slot, struct ramfs_info* info)
{
    if (slot >= ramfs_entries_limit() || !info) return RAMFS_INVALID;
    if (!files[slot].used) return RAMFS_NOT_FOUND;
    memcpy(info->name, files[slot].name, sizeof(info->name));
    info->size = files[slot].size;
    info->directory = files[slot].directory;
    return RAMFS_OK;
}
