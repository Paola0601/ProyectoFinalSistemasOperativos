// Interfaz del teclado PS/2.

#ifndef MINIOS_KEYBOARD_H
#define MINIOS_KEYBOARD_H

void keyboard_init(void);
void keyboard_on_irq(void);
/* Retorna -1 si la cola esta vacia. Preserva IF. */
int keyboard_try_getchar(void);
/* Espera con IF=1. Con IF=0 retorna -1 si no hay datos. */

int keyboard_getchar(void);

#endif
