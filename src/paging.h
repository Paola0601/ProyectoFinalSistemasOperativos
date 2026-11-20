#ifndef MINIOS_PAGING_H
#define MINIOS_PAGING_H

#include "types.h"

#define PAGING_PAGE_SIZE 4096u
#define PAGING_PRESENT  0x001u
#define PAGING_WRITE    0x002u
#define PAGING_USER     0x004u

#ifdef __cplusplus
extern "C" {
#endif

/* Prepara el directorio y mapeo identidad del primer GiB; no activa PG. */
int paging_prepare(void);
/* Habilitar PG solo despues de construir el mapa identidad. */
int paging_enable(void);
int paging_is_enabled(void);
/* Estructuras accesibles por identidad con PG=0 y PG=1. */
int paging_map(uint32_t virtual_address, uint32_t physical_address, uint32_t flags);
int paging_unmap(uint32_t virtual_address);
int paging_lookup(uint32_t virtual_address, uint32_t* physical_address, uint32_t* flags);
uint32_t paging_directory_phys(void);
int paging_commands_init(void);

#ifdef __cplusplus
}
#endif

#endif
