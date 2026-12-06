#ifndef MINIOS_USB_STORAGE_H
#define MINIOS_USB_STORAGE_H

#include "types.h"

#define USB_SECTOR_SIZE 512u

/* Interfaz USB Mass Storage Bulk-Only, SCSI transparente, LUN 0. */
int usb_storage_open(uint32_t* blocks);
int usb_storage_ready(void);
int usb_storage_read(uint32_t lba, uint8_t sector[USB_SECTOR_SIZE]);
const char* usb_storage_error(void);

#endif
