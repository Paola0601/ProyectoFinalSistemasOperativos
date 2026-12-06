#ifndef MINIOS_USB_UHCI_H
#define MINIOS_USB_UHCI_H

#include "types.h"

#define USB_PACKET_BUFFER 512u
enum usb_port_state { USB_NO_CONTROLLER, USB_UNSUPPORTED_CONTROLLER, USB_EMPTY_PORTS, USB_PORT_CONNECTED };
struct usb_endpoint { uint8_t number, max_packet, toggle; };

enum usb_port_state uhci_probe(uint32_t* pci_id);
int uhci_connected(void);
int uhci_open(unsigned port);
int uhci_control(uint8_t request_type, uint8_t request, uint16_t value,
                 uint16_t index, uint8_t* data, unsigned bytes);
int uhci_set_packet(unsigned bytes);
void uhci_set_address(unsigned address);
int uhci_bulk(struct usb_endpoint* endpoint, uint8_t* data, unsigned size, int input);

#endif
