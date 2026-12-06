#ifndef MINIOS_WEB_VIEW_H
#define MINIOS_WEB_VIEW_H
#include "framebuffer.h"

#define WEB_WINDOW_WIDTH 460
#define WEB_WINDOW_HEIGHT 268
void web_init(void);
void web_close(void);
void web_key(int key);
int web_escape(void);
void web_step(void);
void web_draw(struct surface target);
int web_click(int width, int x, int y);
void web_scroll(int rows);
void web_drag_scroll(int y);
#endif
