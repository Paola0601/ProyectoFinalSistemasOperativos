/* Puntero absoluto de QEMU sobre la interfaz VMware VMport. */
#include "vmmouse.h"

enum {
    VMPORT_MAGIC = 0x564D5868u,
    VMPORT_IO = 0x5658,
    GET_VERSION = 10,
    POINTER_DATA = 39,
    POINTER_STATUS = 40,
    POINTER_COMMAND = 41,
    POINTER_ID_REQUEST = 0x45414552u,
    POINTER_ID = 0x3442554Au,
    POINTER_ABSOLUTE = 0x53424152u,
    POINTER_DISABLE = 0xF5
};

struct reply { uint32_t a, b, c, d; };

static struct reply exchange(uint32_t command, uint32_t argument)
{
    struct reply result = {VMPORT_MAGIC, argument, command, VMPORT_IO};
    __asm__ volatile ("inl %%dx, %%eax"
        : "+a"(result.a), "+b"(result.b), "+c"(result.c), "+d"(result.d)
        : : "esi", "edi", "memory");
    return result;
}

void vmmouse_disable(void)
{
    exchange(POINTER_COMMAND, POINTER_DISABLE);
}

int vmmouse_enable(void)
{
    struct reply version = exchange(GET_VERSION, ~VMPORT_MAGIC);
    if (version.b != VMPORT_MAGIC || version.a == 0xffffffffu) return 0;
    exchange(POINTER_COMMAND, POINTER_ID_REQUEST);
    if (exchange(POINTER_STATUS, 0).a != 1 ||
        exchange(POINTER_DATA, 1).a != POINTER_ID) {
        vmmouse_disable();
        return 0;
    }
    exchange(POINTER_COMMAND, POINTER_ABSOLUTE);
    return 1;
}

int vmmouse_read(struct vmmouse_event* event)
{
    uint32_t status = exchange(POINTER_STATUS, 0).a;
    if (status >> 16) return -1;
    if (!status) return 0;
    if (status % 4) return -1;
    struct reply data = exchange(POINTER_DATA, 4);
    if (data.b > 65535 || data.c > 65535 || (data.a & 0x10000)) return -1;
    event->wheel = (int32_t)data.d;
    event->x = data.b;
    event->y = data.c;
    event->buttons = ((data.a & 0x20) >> 5) | ((data.a & 0x10) >> 3) |
                     ((data.a & 0x08) >> 1);
    return 1;
}
