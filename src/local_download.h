#ifndef MINIOS_LOCAL_DOWNLOAD_H
#define MINIOS_LOCAL_DOWNLOAD_H
#include "types.h"
const char* download_destination(const char* filename);
const char* download_save(const char* filename, const void* content, size_t size);
void local_download(const char* filename);
#endif
