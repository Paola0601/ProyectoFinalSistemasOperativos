// Interfaz de memoria y cadenas.

#ifndef MINIOS_STRING_H
#define MINIOS_STRING_H

#include "types.h"

void* memcpy(void* dst, const void* src, size_t len);
void* memset(void* dst, int value, size_t len);
int   memcmp(const void* a, const void* b, size_t len);

size_t strlen(const char* s);
int    strcmp(const char* a, const char* b);

#endif
