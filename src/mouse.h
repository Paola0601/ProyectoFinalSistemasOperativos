#ifndef MINIOS_MOUSE_H
#define MINIOS_MOUSE_H
#include "types.h"
struct mouse_state {
    int x, y, click_x, click_y, release_x, release_y;
    int wheel;
    unsigned buttons, left_presses;
};
/* Inicializar con IF=0, despues del teclado. */
int mouse_init(void);
int mouse_available(void);
/* Se negocia al abrir el escritorio y conserva PS/2 como respaldo. */
void mouse_prefer_absolute(void);
int mouse_is_absolute(void);
void mouse_on_irq(void);
struct mouse_state mouse_sample(void);
#endif
