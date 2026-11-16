#include "ramfs.h"
#include "string.h"

static struct ramfs_file {
    int used;
    char name[RAMFS_NAME_MAX + 1];
    size_t size;
    uint8_t data[RAMFS_DATA_MAX];
} files[RAMFS_MAX_FILES];

static int valid_name(const char* name)
{
    if (!name || !name[0]) return 0;
    for (size_t i = 0; i <= RAMFS_NAME_MAX; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!c) return strcmp(name, ".") != 0 && strcmp(name, "..") != 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return 0;
    }
    return 0;
}
static int find(const char* name)
{
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++)
        if (files[i].used && strcmp(files[i].name, name) == 0) return (int)i;
    return RAMFS_NOT_FOUND;
}
void ramfs_init(void) { memset(files, 0, sizeof(files)); }
int ramfs_create(const char* name)
{
    if (!valid_name(name)) return RAMFS_INVALID;
    if (find(name) >= 0) return RAMFS_EXISTS;
    for (size_t i = 0; i < RAMFS_MAX_FILES; i++) {
        if (!files[i].used) {
            memset(&files[i], 0, sizeof(files[i]));
            memcpy(files[i].name, name, strlen(name) + 1);
            files[i].used = 1;
            return RAMFS_OK;
        }
    }
    return RAMFS_FULL;
}
int ramfs_write(const char* name, const void* data, size_t size)
{
    if (!valid_name(name) || (!data && size)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    if (size > RAMFS_DATA_MAX) return RAMFS_TOO_LARGE;
    if (size) memcpy(files[slot].data, data, size);
    if (size < RAMFS_DATA_MAX)
        memset(files[slot].data + size, 0, RAMFS_DATA_MAX - size);
    files[slot].size = size;
    return RAMFS_OK;
}
int ramfs_append(const char* name, const void* data, size_t size)
{
    if (!valid_name(name) || (!data && size)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    /* Comparar con el espacio restante evita overflow y escrituras parciales. */
    if (size > RAMFS_DATA_MAX - files[slot].size) return RAMFS_TOO_LARGE;
    if (size) memcpy(files[slot].data + files[slot].size, data, size);
    files[slot].size += size;
    return RAMFS_OK;
}
int ramfs_read(const char* name, void* buffer, size_t capacity, size_t* size)
{
    if (!valid_name(name) || !size || (!buffer && capacity)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    *size = files[slot].size;
    if (capacity < *size) return RAMFS_TOO_LARGE;
    if (*size) memcpy(buffer, files[slot].data, *size);
    return RAMFS_OK;
}
int ramfs_remove(const char* name)
{
    if (!valid_name(name)) return RAMFS_INVALID;
    int slot = find(name);
    if (slot < 0) return slot;
    memset(&files[slot], 0, sizeof(files[slot]));
    return RAMFS_OK;
}
int ramfs_stat(size_t slot, struct ramfs_info* info)
{
    if (slot >= RAMFS_MAX_FILES || !info) return RAMFS_INVALID;
    if (!files[slot].used) return RAMFS_NOT_FOUND;
    memcpy(info->name, files[slot].name, sizeof(info->name));
    info->size = files[slot].size;
    return RAMFS_OK;
}
