#ifndef MINIOS_PCI_H
#define MINIOS_PCI_H
#include "io.h"

/* Configuration mechanism 1, bus PCI principal del QEMU PC. */
static inline void pci_select(unsigned dev, unsigned fn, unsigned offset)
{
    outl(0xcf8, 0x80000000u | (dev << 11) | (fn << 8) | offset);
}

static inline uint32_t pci_read(unsigned dev, unsigned fn, unsigned offset)
{
    pci_select(dev, fn, offset);
    return inl(0xcfc);
}
#endif
