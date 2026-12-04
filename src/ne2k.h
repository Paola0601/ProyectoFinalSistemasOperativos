#ifndef MINIOS_NE2K_H
#define MINIOS_NE2K_H
#include "types.h"
#define ETHERNET_MAX_FRAME 1514
int ne2k_init(uint8_t mac[6]);
int ne2k_active(void);
void ne2k_send(const uint8_t* frame, size_t size);
/* La capacidad de frame debe ser de ETHERNET_MAX_FRAME bytes. */
size_t ne2k_receive(uint8_t frame[ETHERNET_MAX_FRAME]);
#endif
