#include "usb_uhci.h"
#include "pci.h"
#include "pit.h"
#include "string.h"

enum {
    REG_COMMAND = 0, REG_STATUS = 2, REG_INTERRUPT = 4, REG_FRAME_INDEX = 6,
    REG_FRAME_LIST = 8, REG_PORT = 0x10,
    RUN = 1, HOST_RESET = 2, HALTED = 1 << 5, FATAL = (1 << 3) | (1 << 4),
    PORT_PRESENT = 1, PORT_CHANGED = 2, PORT_ENABLED = 4, PORT_ENABLE_CHANGED = 8,
    PORT_LOW_SPEED = 1 << 8, PORT_RESET = 1 << 9,
    LINK_END = 1, LINK_QH = 2, LINK_DEPTH = 4,
    TD_ACTIVE = 1 << 23, TD_ERRORS = 0x760000, TD_RETRIES = 3 << 27,
    PID_SETUP = 0x2d, PID_IN = 0x69, PID_OUT = 0xe1,
    USB_WAIT = 40, MAX_TDS = USB_PACKET_BUFFER / 8 + 2
};

struct descriptor {
    uint32_t link;
    volatile uint32_t status;
    uint32_t token, data;
};
struct queue_head { uint32_t link; volatile uint32_t element; };

static uint32_t frames[1024] __attribute__((aligned(4096)));
static struct queue_head queue __attribute__((aligned(16)));
static struct descriptor descriptors[MAX_TDS] __attribute__((aligned(16)));
static uint8_t bounce[USB_PACKET_BUFFER] __attribute__((aligned(4096)));
static uint8_t setup[8] __attribute__((aligned(16)));

static struct {
    uint32_t id, other_id;
    uint16_t io, port;
    uint8_t dev, fn, address, packet;
    int found, live;
} hc;

static uint32_t dma_address(const void* p)
{
    /* El kernel i386 mantiene estas páginas de .bss con mapeo identidad. */
    return (uint32_t)p;
}

static void barrier(void) { __asm__ volatile ("" ::: "memory"); }

static void wait_irq(void)
{
    __asm__ volatile ("hlt" ::: "memory");
}

static void delay(unsigned ticks)
{
    uint32_t begin = pit_ticks();
    while ((uint32_t)(pit_ticks() - begin) < ticks) wait_irq();
}

static void find_host(void)
{
    if (hc.found) return;
    hc.found = 1;
    for (unsigned dev = 0; dev < 32; ++dev) {
        if ((pci_read(dev, 0, 0) & 0xffff) == 0xffff) continue;
        unsigned functions = (pci_read(dev, 0, 0xc) & 0x00800000u) ? 8 : 1;
        for (unsigned fn = 0; fn < functions; ++fn) {
            uint32_t id = pci_read(dev, fn, 0);
            if ((id & 0xffff) == 0xffff) continue;
            uint32_t code = pci_read(dev, fn, 8) >> 8;
            if ((code >> 8) != 0x0c03) continue;
            hc.other_id = id;
            uint32_t bar = pci_read(dev, fn, 0x20);
            uint32_t io = bar & ~3u;
            if (code != 0x0c0300 || !(bar & 1) || !io || io > 0xffe0) continue;
            hc.io = io;
            hc.id = id;
            hc.dev = dev;
            hc.fn = fn;
            /* No escribir la mitad PCI status, que contiene bits W1C. */
            uint16_t command = pci_read(dev, fn, 4);
            outw(0xcfc, command | 5u);
            return;
        }
    }
}

enum usb_port_state uhci_probe(uint32_t* id)
{
    find_host();
    if (id) *id = hc.id ? hc.id : hc.other_id;
    if (!hc.io) return hc.other_id ? USB_UNSUPPORTED_CONTROLLER : USB_NO_CONTROLLER;
    uint16_t a = inw(hc.io + REG_PORT), b = inw(hc.io + REG_PORT + 2);
    if (a == 0xffff || b == 0xffff) return USB_UNSUPPORTED_CONTROLLER;
    return (a | b) & PORT_PRESENT ? USB_PORT_CONNECTED : USB_EMPTY_PORTS;
}

int uhci_connected(void)
{
    if (!hc.live) return 0;
    uint16_t status = inw(hc.port);
    return (status & (PORT_PRESENT | PORT_ENABLED | PORT_CHANGED)) ==
           (PORT_PRESENT | PORT_ENABLED);
}

static int wait_register(uint16_t reg, unsigned mask, unsigned equals)
{
    uint32_t start = pit_ticks();
    do {
        if ((inw(hc.io + reg) & mask) == equals) return 1;
        wait_irq();
    } while ((uint32_t)(pit_ticks() - start) < USB_WAIT);
    return 0;
}

int uhci_open(unsigned port)
{
    if (port > 1 || uhci_probe(0) != USB_PORT_CONNECTED) return 0;
    hc.live = 0;
    hc.port = hc.io + REG_PORT + port * 2;
    uint16_t status = inw(hc.port);
    if (!(status & PORT_PRESENT) || (status & PORT_LOW_SPEED)) return 0;

    outw(hc.io + REG_COMMAND, HOST_RESET);
    if (!wait_register(REG_COMMAND, HOST_RESET, 0)) return 0;
    outw(hc.io + REG_INTERRUPT, 0);
    outw(hc.io + REG_STATUS, 0x1f);
    outw(hc.io + REG_FRAME_INDEX, 0);
    queue.link = queue.element = LINK_END;
    for (unsigned i = 0; i < 1024; ++i) frames[i] = dma_address(&queue) | LINK_QH;
    outl(hc.io + REG_FRAME_LIST, dma_address(frames));

    uint16_t clear_changes = PORT_CHANGED | PORT_ENABLE_CHANGED;
    outw(hc.port, PORT_RESET | clear_changes);
    delay(6);
    outw(hc.port, clear_changes);
    delay(2);
    outw(hc.port, PORT_ENABLED | clear_changes);
    delay(2);
    outw(hc.port, PORT_ENABLED | clear_changes);
    hc.address = 0;
    hc.packet = 8;
    hc.live = 1;
    return uhci_connected();
}

static void token(unsigned at, unsigned pid, unsigned ep, unsigned toggle, void* data, unsigned size)
{
    descriptors[at] = (struct descriptor){
        .link = dma_address(&descriptors[at + 1]) | LINK_DEPTH,
        .status = TD_RETRIES | TD_ACTIVE | 0x7ffu,
        .token = ((size ? size - 1 : 0x7ffu) << 21) | (toggle << 19) |
                 (ep << 15) | (hc.address << 8) | pid,
        .data = data ? dma_address(data) : 0
    };
}

static int submit(unsigned count)
{
    if (!uhci_connected()) return 0;
    descriptors[count - 1].link = LINK_END;
    queue.element = dma_address(descriptors);
    barrier();
    outw(hc.io + REG_STATUS, 0x1f);
    outw(hc.io + REG_COMMAND, RUN);
    uint32_t start = pit_ticks();
    unsigned at = 0;
    int valid = 0;
    while (uhci_connected() && !(inw(hc.io + REG_STATUS) & FATAL)) {
        uint32_t status = descriptors[at].status;
        if (status & TD_ERRORS) break;
        if (!(status & TD_ACTIVE)) {
            unsigned actual = (status + 1) & 0x7ffu;
            unsigned expected = ((descriptors[at].token >> 21) + 1) & 0x7ffu;
            if (actual != expected) break;
            if (++at == count) { valid = 1; break; }
            continue;
        }
        if ((uint32_t)(pit_ticks() - start) >= USB_WAIT) break;
        wait_irq();
    }
    outw(hc.io + REG_COMMAND, 0);
    if (!wait_register(REG_STATUS, HALTED, HALTED)) {
        outw(hc.io + REG_COMMAND, HOST_RESET);
        hc.live = 0;
        return 0;
    }
    queue.element = LINK_END;
    return valid;
}

static int valid_packet(unsigned packet)
{
    return packet == 8 || packet == 16 || packet == 32 || packet == 64;
}

int uhci_set_packet(unsigned bytes)
{
    if (!valid_packet(bytes)) return 0;
    hc.packet = bytes;
    return 1;
}

void uhci_set_address(unsigned address)
{
    delay(2); /* El dispositivo tiene al menos 2 ms para activar la dirección. */
    hc.address = address;
}

static void word(uint8_t* out, unsigned value)
{
    out[0] = value;
    out[1] = value >> 8;
}

int uhci_control(uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                 uint8_t* data, unsigned bytes)
{
    if (bytes > sizeof(bounce) || (bytes && !data) || !uhci_connected()) return 0;
    setup[0] = type;
    setup[1] = request;
    word(setup + 2, value);
    word(setup + 4, index);
    word(setup + 6, bytes);
    unsigned pid = (type & 0x80) ? PID_IN : PID_OUT;
    token(0, PID_SETUP, 0, 0, setup, sizeof(setup));
    unsigned count = 1;
    for (unsigned offset = 0; offset < bytes; offset += hc.packet) {
        unsigned size = bytes - offset < hc.packet ? bytes - offset : hc.packet;
        if (pid == PID_OUT) memcpy(bounce + offset, data + offset, size);
        token(count, pid, 0, count & 1, bounce + offset, size);
        ++count;
    }
    token(count++, pid == PID_IN ? PID_OUT : PID_IN, 0, 1, 0, 0);
    if (!submit(count)) return 0;
    if (bytes && pid == PID_IN) memcpy(data, bounce, bytes);
    return 1;
}

int uhci_bulk(struct usb_endpoint* endpoint, uint8_t* data, unsigned size, int input)
{
    if (!endpoint->number || !valid_packet(endpoint->max_packet) ||
        !size || size > sizeof(bounce) || !uhci_connected()) return 0;
    if (!input) memcpy(bounce, data, size);
    unsigned count = 0;
    unsigned packet = endpoint->max_packet;
    for (unsigned offset = 0; offset < size; offset += packet) {
        unsigned part = size - offset < packet ? size - offset : packet;
        token(count, input ? PID_IN : PID_OUT, endpoint->number,
              (endpoint->toggle + count) & 1, bounce + offset, part);
        ++count;
    }
    if (!submit(count)) return 0;
    endpoint->toggle ^= count & 1;
    if (input) memcpy(data, bounce, size);
    return 1;
}
