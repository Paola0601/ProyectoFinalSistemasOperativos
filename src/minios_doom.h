#ifndef MINIOS_DOOM_H
#define MINIOS_DOOM_H
#include "types.h"

#ifdef MINIOS_DOOM
void minios_doom_mount(uint32_t mbi);
int minios_doom_available(void);
const char* minios_doom_play(void);
#else
static inline void minios_doom_mount(uint32_t mbi) { (void)mbi; }
static inline int minios_doom_available(void) { return 0; }
static inline const char* minios_doom_play(void) { return "Freedoom: inicia con make run-doom"; }
#endif
#endif
