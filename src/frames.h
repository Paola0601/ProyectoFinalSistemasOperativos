#ifndef MINIOS_FRAMES_H
#define MINIOS_FRAMES_H

#include "types.h"

/* Frames fisicos de 4 KiB. Direccion 0 significa fallo de asignacion. */
#define FRAME_SIZE 4096u

/* Compatibilidad con modulos escritos en C++. */
#ifdef __cplusplus
extern "C" {
#endif

/* Inicializar a partir de Multiboot2; falla de forma segura con datos invalidos. */
int frames_init(uint32_t mbi);

/* Devuelve una direccion fisica, no un puntero a memoria virtual. */
uint32_t frames_alloc(void);

/* Reserva un frame debajo de limite_exclusivo, sin tomar frames mas altos. */
uint32_t frames_alloc_below(uint32_t limite_exclusivo);

/* Solo libera frames obtenidos mediante frames_alloc; rechaza doble liberacion. */
int frames_free(uint32_t physical_address);

/* Registrar comandos framesinfo y frametest sin modificar shell.c. */
void frames_stats(uint32_t* available, uint32_t* allocated);
int frames_commands_init(void);

#ifdef __cplusplus
}
#endif

#endif
