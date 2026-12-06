#ifndef MINIOS_DESKTOP_USB_H
#define MINIOS_DESKTOP_USB_H

#include "framebuffer.h"
#include "usb_fat.h"

#define DESKTOP_USB_FILES 24
struct desktop_usb {
    struct usb_file files[DESKTOP_USB_FILES];
    uint8_t preview[USB_TEXT_LIMIT];
    size_t size;
    unsigned count, selected, visible, scroll, scroll_limit, page_rows;
    int more, reading;
    const char* message;
};

void desktop_usb_refresh(struct desktop_usb* usb);
void desktop_usb_draw(struct desktop_usb* usb, struct surface target);
void desktop_usb_key(struct desktop_usb* usb, int key);
/* Devuelve 0 al cerrar la vista USB. */
int desktop_usb_click(struct desktop_usb* usb, int width, int height, int x, int y);

#endif
