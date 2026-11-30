#ifndef MINIOS_VMMOUSE_H
#define MINIOS_VMMOUSE_H
#include "types.h"

struct vmmouse_event {
    unsigned x, y, buttons;
    int32_t wheel;
};

/* Posiciones normalizadas de 0 a 65535. Devuelve 1 por evento, 0 sin datos
 * y -1 si el dispositivo dejo de responder. */
int vmmouse_enable(void);
int vmmouse_read(struct vmmouse_event* event);
void vmmouse_disable(void);
#endif
