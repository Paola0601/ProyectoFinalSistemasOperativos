// Interfaz del teclado PS/2.

#ifndef MINIOS_KEYBOARD_H
#define MINIOS_KEYBOARD_H

enum { KEY_LEFT = 128, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_SAVE, KEY_FULLSCREEN, KEY_PAGE_UP, KEY_PAGE_DOWN, KEY_END,
       KEY_SCROLL_UP, KEY_SCROLL_DOWN, KEY_HOME, KEY_RENAME, KEY_MOVE, KEY_ADDRESS, KEY_WEB_RELOAD,
       KEY_SELECT_ALL, KEY_COPY, KEY_CUT, KEY_PASTE, KEY_UNDO, KEY_REDO,
       KEY_TERM_COPY, KEY_TERM_PASTE, KEY_SELECT_LEFT, KEY_SELECT_RIGHT, KEY_DELETE, KEY_USB,
       KEY_SELECT_HOME, KEY_SELECT_END };
/* Habilita teclas de escritorio, descarta eventos de la vista anterior. */
void keyboard_desktop_mode(int enabled);
#ifdef MINIOS_DOOM
/* En modo exclusivo entrega bytes PS/2 para distinguir presion y liberacion. */
void keyboard_scan_mode(int enabled);
#endif
void keyboard_init(void);
void keyboard_on_irq(void);
/* Retorna -1 si la cola esta vacia. Preserva IF. */
int keyboard_try_getchar(void);
/* Espera con IF=1. Con IF=0 retorna -1 si no hay datos. */

int keyboard_getchar(void);

#endif
