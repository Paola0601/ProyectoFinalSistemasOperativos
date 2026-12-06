#ifndef MINIOS_USB_FAT_H
#define MINIOS_USB_FAT_H

#include "types.h"
#include "usb_uhci.h"

#define USB_TEXT_LIMIT 4096u
#define USB_SHORT_NAME 13u
struct usb_file { char name[USB_SHORT_NAME]; uint32_t size; };

const char* usb_volume_status(uint32_t* pci_id);
const char* usb_volume_detail(void);
const char* usb_files_list(struct usb_file* entries, unsigned capacity, unsigned* count, int* more);
const char* usb_file_read(const char* name, uint8_t* text, size_t capacity, size_t* size);
const char* usb_file_copy(const char* name, const uint8_t* text, size_t size);
void usb_cat_command(const char* args);

#endif
