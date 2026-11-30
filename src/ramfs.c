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
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++)
        if (files[i].used && strcmp(files[i].name, name) == 0) return (int)i;
    return RAMFS_NOT_FOUND;
}
void ramfs_init(void) { memset(files, 0, sizeof(files)); }
static int create(const char* name, int directory)
{
    if (!ramfs_name_valid(name)) return RAMFS_INVALID;
    if (find(name) >= 0) return RAMFS_EXISTS;
    size_t length = ramfs_parent_length(name);
    if (length) {
        char parent[RAMFS_NAME_MAX + 1];
        memcpy(parent, name, length);
        parent[length] = 0;
        int slot = find(parent);
        if (slot < 0) return slot;
        if (!files[slot].directory) return RAMFS_INVALID;
    }
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++) {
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
    if (size > RAMFS_DATA_MAX) return RAMFS_TOO_LARGE;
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
    if (size > RAMFS_DATA_MAX - files[slot].size) return RAMFS_TOO_LARGE;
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
        for (size_t i = 0; i < RAMFS_MAX_FILES; i++)
            if (files[i].used && files[i].name[length] == '/' &&
                !memcmp(files[i].name, name, length)) return RAMFS_NOT_EMPTY;
    }
    memset(&files[slot], 0, sizeof(files[slot]));
    return RAMFS_OK;
}
int ramfs_stat(size_t slot, struct ramfs_info* info)
{
    if (slot >= RAMFS_MAX_FILES || !info) return RAMFS_INVALID;
    if (!files[slot].used) return RAMFS_NOT_FOUND;
    memcpy(info->name, files[slot].name, sizeof(info->name));
    info->size = files[slot].size;
    info->directory = files[slot].directory;
    return RAMFS_OK;
}
