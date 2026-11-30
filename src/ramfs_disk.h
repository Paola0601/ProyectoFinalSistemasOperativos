#ifndef MINIOS_RAMFS_DISK_H
#define MINIOS_RAMFS_DISK_H
void ramfs_disk_load(void);
int ramfs_disk_available(void);
int ramfs_disk_restored(void);
int ramfs_disk_sync(void);
void ramfs_disk_command(const char* args);
#endif
