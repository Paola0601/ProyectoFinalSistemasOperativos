#include "ne2k.h"
#include "klog.h"
#include "pci.h"

/* RTL8029 de QEMU. DMA remoto por puerto, recepcion por sondeo. */
enum {
    REG_COMMAND = 0, REG_START = 1, REG_STOP = 2, REG_BOUNDARY = 3,
    REG_TX_PAGE = 4, REG_TX_COUNT = 5, REG_ISR = 7,
    REG_REMOTE_ADDRESS = 8, REG_REMOTE_COUNT = 10,
    REG_RX_CONFIG = 12, REG_TX_CONFIG = 13, REG_DATA_CONFIG = 14, REG_IRQ_MASK = 15,
    REG_ADDRESS_PAGE1 = 1, REG_CURRENT_PAGE1 = 7, PORT_DATA = 16, PORT_RESET = 31,
    STOP_PAGE0 = 0x21, RUN_PAGE0 = 0x22, RUN_PAGE1 = 0x62,
    REMOTE_READ = 0x0a, REMOTE_WRITE = 0x12, TRANSMIT = 0x26,
    TX_PAGE = 0x40, RING_START = 0x46, RING_END = 0x80
};

static uint16_t port;
static unsigned next_page;

static void reg_write(unsigned reg, unsigned value)
{
    outb(port + reg, value);
}

static void write_pair(unsigned reg, unsigned value)
{
    reg_write(reg, value & 0xff);
    reg_write(reg + 1, value >> 8);
}

static void begin_dma(unsigned address, unsigned size, unsigned command)
{
    reg_write(REG_COMMAND, RUN_PAGE0);
    reg_write(REG_ISR, 0x40);
    write_pair(REG_REMOTE_ADDRESS, address);
    write_pair(REG_REMOTE_COUNT, size);
    reg_write(REG_COMMAND, command);
}

static void read_ram(unsigned address, uint8_t* data, size_t size)
{
    begin_dma(address, size, REMOTE_READ);
    for (size_t i = 0; i < size; ++i) data[i] = inb(port + PORT_DATA);
    reg_write(REG_COMMAND, RUN_PAGE0);
}

static uint16_t find_port(void)
{
    for (unsigned dev = 0; dev < 32; ++dev) {
        if ((pci_read(dev, 0, 0) & 0xffff) == 0xffff) continue;
        unsigned functions = (pci_read(dev, 0, 0xc) & 0x00800000u) ? 8 : 1;
        for (unsigned fn = 0; fn < functions; ++fn) {
            if (pci_read(dev, fn, 0) != 0x802910ecu) continue;
            uint32_t bar = pci_read(dev, fn, 0x10);
            if (!(bar & 1) || bar < 0x100 || bar >= 0xffe0) continue;
            uint16_t command = pci_read(dev, fn, 4);
            pci_select(dev, fn, 4);
            outw(0xcfc, command | 1);
            return bar & ~3u;
        }
    }
    return 0;
}

int ne2k_init(uint8_t mac[6])
{
    port = find_port();
    if (!port) return 0;
    reg_write(PORT_RESET, inb(port + PORT_RESET));
    reg_write(REG_COMMAND, STOP_PAGE0);
    reg_write(REG_IRQ_MASK, 0);
    reg_write(REG_ISR, 0x7f);
    reg_write(REG_DATA_CONFIG, 0x48); /* Datos de 8 bits, FIFO de 8 bytes. */
    reg_write(REG_RX_CONFIG, 0x20);  /* No recibir durante la configuracion. */
    reg_write(REG_TX_CONFIG, 2);
    uint8_t prom[32];
    read_ram(0, prom, sizeof(prom));
    if (prom[28] != 0x57 || prom[30] != 0x57) { port = 0; return 0; }
    reg_write(REG_START, RING_START);
    reg_write(REG_STOP, RING_END);
    reg_write(REG_BOUNDARY, RING_START);
    next_page = RING_START + 1;
    reg_write(REG_COMMAND, RUN_PAGE1);
    for (unsigned i = 0; i < 6; ++i) {
        mac[i] = prom[2 * i];
        reg_write(REG_ADDRESS_PAGE1 + i, mac[i]);
    }
    reg_write(REG_CURRENT_PAGE1, next_page);
    reg_write(REG_COMMAND, RUN_PAGE0);
    reg_write(REG_TX_CONFIG, 0);
    reg_write(REG_RX_CONFIG, 4); /* Unicast y ARP broadcast. */
    klog_event("red", "NE2000 PCI activo");
    return 1;
}

int ne2k_active(void) { return port != 0; }

void ne2k_send(const uint8_t* frame, size_t size)
{
    if (!port || size < 14 || size > ETHERNET_MAX_FRAME) return;
    size_t len = size < 60 ? 60 : size;
    begin_dma(TX_PAGE * 256, len, REMOTE_WRITE);
    for (size_t i = 0; i < len; ++i)
        reg_write(PORT_DATA, i < size ? frame[i] : 0);
    reg_write(REG_COMMAND, RUN_PAGE0);
    reg_write(REG_TX_PAGE, TX_PAGE);
    write_pair(REG_TX_COUNT, len);
    reg_write(REG_COMMAND, TRANSMIT);
}

size_t ne2k_receive(uint8_t frame[ETHERNET_MAX_FRAME])
{
    if (!port) return 0;
    reg_write(REG_COMMAND, RUN_PAGE1);
    unsigned current = inb(port + REG_CURRENT_PAGE1);
    reg_write(REG_COMMAND, RUN_PAGE0);
    if (current == next_page || current < RING_START || current >= RING_END) return 0;
    uint8_t header[4];
    unsigned address = next_page * 256;
    read_ram(address, header, sizeof(header));
    unsigned frame_size = header[2] | ((unsigned)header[3] << 8);
    unsigned following = header[1];
    if (following < RING_START || following >= RING_END || following == next_page) {
        following = current;
        frame_size = 0;
    }
    next_page = following;
    size_t size = 0;
    if ((header[0] & 1) && frame_size >= 18 && frame_size <= ETHERNET_MAX_FRAME + 4) {
        size = frame_size - 4; /* El contador incluye 4 bytes de FCS. */
        /* El acceso remoto del RTL8029 vuelve al inicio al alcanzar PStop. */
        read_ram(address + sizeof(header), frame, size);
    }
    reg_write(REG_BOUNDARY, following == RING_START ? RING_END - 1 : following - 1);
    reg_write(REG_ISR, 1);
    return size;
}
