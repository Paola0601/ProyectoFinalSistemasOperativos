#include "usb_storage.h"
#include "usb_uhci.h"
#include "string.h"

enum {
    GET_DESCRIPTOR = 6, SET_ADDRESS = 5, SET_CONFIGURATION = 9,
    DEVICE = 1, CONFIGURATION = 2, INTERFACE = 4, ENDPOINT = 5,
    CBW_SIGNATURE = 0x43425355u, CSW_SIGNATURE = 0x53425355u
};

static struct {
    struct usb_endpoint input, output;
    uint32_t capacity, tag;
    const char* error;
} storage;
static uint8_t config[USB_PACKET_BUFFER];

static uint32_t little32(const uint8_t* p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t big32(const uint8_t* p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put_little(uint8_t* p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) { p[i] = value; value >>= 8; }
}

static int fail(const char* message)
{
    storage.capacity = 0;
    storage.error = message;
    return 0;
}

static int valid_endpoints(unsigned size)
{
    int mass = 0;
    storage.input = storage.output = (struct usb_endpoint){0};
    for (unsigned offset = 0; offset + 2 <= size;) {
        uint8_t* d = config + offset;
        unsigned length = d[0];
        if (length < 2 || length > size - offset) return 0;
        if (d[1] == INTERFACE && length >= 9) {
            mass = d[3] == 0 && d[5] == 8 && d[6] == 6 && d[7] == 0x50;
            storage.input = storage.output = (struct usb_endpoint){0};
        } else if (mass && d[1] == ENDPOINT && length >= 7 && (d[3] & 3) == 2) {
            unsigned number = d[2] & 15;
            unsigned packet = d[4] | (unsigned)d[5] << 8;
            if (number && (packet == 8 || packet == 16 || packet == 32 || packet == 64)) {
                struct usb_endpoint* ep = (d[2] & 0x80) ? &storage.input : &storage.output;
                *ep = (struct usb_endpoint){number, packet, 0};
                if (storage.input.number && storage.output.number) return 1;
            }
        }
        offset += length;
    }
    return 0;
}

static int enumerate(void)
{
    uint8_t descriptor[8];
    if (!uhci_control(0x80, GET_DESCRIPTOR, DEVICE << 8, 0, descriptor, sizeof(descriptor)) ||
        descriptor[0] != 18 || descriptor[1] != DEVICE || !uhci_set_packet(descriptor[7]) ||
        !uhci_control(0, SET_ADDRESS, 1, 0, 0, 0)) return 0;
    uhci_set_address(1);
    if (!uhci_control(0x80, GET_DESCRIPTOR, CONFIGURATION << 8, 0, config, 9) ||
        config[0] != 9 || config[1] != CONFIGURATION || !config[5]) return 0;
    unsigned size = config[2] | (unsigned)config[3] << 8;
    if (size < 9 || size > sizeof(config) ||
        !uhci_control(0x80, GET_DESCRIPTOR, CONFIGURATION << 8, 0, config, size) ||
        !valid_endpoints(size)) return 0;
    return uhci_control(0, SET_CONFIGURATION, config[5], 0, 0, 0);
}

/* Todas las órdenes con datos son Data-In. Nunca se construyen CDB de escritura. */
static int request(const uint8_t* cdb, unsigned length, uint8_t* payload, unsigned size)
{
    uint8_t cbw[31] = {0}, csw[13];
    uint32_t tag = ++storage.tag;
    put_little(cbw, CBW_SIGNATURE);
    put_little(cbw + 4, tag);
    put_little(cbw + 8, size);
    cbw[12] = 0x80;
    cbw[14] = length;
    memcpy(cbw + 15, cdb, length);
    if (!uhci_bulk(&storage.output, cbw, sizeof(cbw), 0) ||
        (size && !uhci_bulk(&storage.input, payload, size, 1)) ||
        !uhci_bulk(&storage.input, csw, sizeof(csw), 1) ||
        little32(csw) != CSW_SIGNATURE || little32(csw + 4) != tag ||
        little32(csw + 8) > size || csw[12] > 1) return -1;
    return csw[12] || little32(csw + 8) ? 0 : 1;
}

static int capacity(uint32_t* blocks)
{
    uint8_t ready[6] = {0}, sense[6] = {0x03, 0, 0, 0, 18, 0}, info[18];
    uint8_t read_capacity[10] = {0x25};
    int status = request(ready, sizeof(ready), 0, 0);
    if (status == 0) {
        if (request(sense, sizeof(sense), info, sizeof(info)) != 1) return 0;
        status = request(ready, sizeof(ready), 0, 0);
    }
    if (status != 1 || request(read_capacity, sizeof(read_capacity), info, 8) != 1 ||
        big32(info + 4) != USB_SECTOR_SIZE || big32(info) == 0xffffffffu) return 0;
    *blocks = big32(info) + 1;
    return 1;
}

int usb_storage_ready(void)
{
    return storage.capacity && uhci_connected();
}

int usb_storage_open(uint32_t* blocks)
{
    if (usb_storage_ready()) { *blocks = storage.capacity; return 1; }
    enum usb_port_state port = uhci_probe(0);
    if (port == USB_NO_CONTROLLER) return fail("USB sin controlador");
    if (port == USB_UNSUPPORTED_CONTROLLER) return fail("Controlador USB sin soporte UHCI");
    if (port == USB_EMPTY_PORTS) return fail("USB sin dispositivo");
    const char* error = "USB conectado sin almacenamiento compatible";
    for (unsigned i = 0; i < 2; ++i) {
        if (!uhci_open(i) || !enumerate()) continue;
        if (capacity(blocks)) {
            storage.capacity = *blocks;
            storage.error = 0;
            return 1;
        }
        error = "USB requiere un disco de sectores de 512 bytes";
    }
    if (uhci_probe(0) == USB_EMPTY_PORTS) error = "USB desconectado";
    return fail(error);
}

int usb_storage_read(uint32_t lba, uint8_t sector[USB_SECTOR_SIZE])
{
    if (!usb_storage_ready()) return fail("USB desconectado");
    if (lba >= storage.capacity) return fail("Sector USB fuera del disco");
    uint8_t cdb[10] = {0x28, 0, lba >> 24, lba >> 16, lba >> 8, lba, 0, 0, 1, 0};
    if (request(cdb, sizeof(cdb), sector, USB_SECTOR_SIZE) == 1) return 1;
    return fail(uhci_connected() ? "Error al leer el bloque USB" : "USB desconectado");
}

const char* usb_storage_error(void) { return storage.error; }
