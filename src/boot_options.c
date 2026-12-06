#include "boot_options.h"
#include "io.h"
#include "string.h"

enum { FW_SELECTOR = 0x510, FW_DATA = 0x511, FW_SIGNATURE = 0, FW_DIRECTORY = 0x19 };

static uint32_t read_be(unsigned bytes)
{
    uint32_t value = 0;
    while (bytes--) value = (value << 8) | inb(FW_DATA);
    return value;
}

int boot_console_requested(void)
{
    outw(FW_SELECTOR, FW_SIGNATURE);
    if (read_be(4) != 0x51454d55u) return 0; /* QEMU */
    outw(FW_SELECTOR, FW_DIRECTORY);
    uint32_t count = read_be(4);
    if (count > 1024) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t size = read_be(4);
        uint16_t selector = read_be(2);
        (void)read_be(2);
        char name[57];
        for (unsigned n = 0; n < sizeof(name) - 1; ++n) name[n] = inb(FW_DATA);
        name[sizeof(name) - 1] = 0;
        if (strcmp(name, "opt/minios/console") || !size) continue;
        outw(FW_SELECTOR, selector);
        return inb(FW_DATA) == '1';
    }
    return 0;
}
