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

/* Prepara un directorio y mapeo identidad de 4 MiB; NO habilita CR0.PG. */
int paging_prepare(void);
/* Funciones utilizables mientras la paginacion permanece desactivada. */
int paging_map(uint32_t virtual_address, uint32_t physical_address, uint32_t flags);
int paging_unmap(uint32_t virtual_address);
int paging_lookup(uint32_t virtual_address, uint32_t* physical_address, uint32_t* flags);
uint32_t paging_directory_phys(void);
int paging_commands_init(void);

#ifdef __cplusplus
}
#endif

#endif
