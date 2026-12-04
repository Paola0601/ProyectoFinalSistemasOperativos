#include "local_download.h"
#include "console.h"
#include "ne2k.h"
#include "pit.h"
#include "ramfs.h"
#include "ramfs_disk.h"
#include "string.h"

/* Perfil de laboratorio QEMU -netdev user: IP fija y TFTP local (RFC 1350). */
enum { ETH = 14, IP = 20, UDP = 8, ARP = 28, TFTP_PORT = 69, WAIT_TICKS = 100 };
enum { ETH_IP = 0x0800, ETH_ARP = 0x0806, TFTP_RRQ = 1, TFTP_DATA = 3, TFTP_ACK = 4, TFTP_ERROR = 5 };

static const uint8_t our_ip[] = {10, 0, 2, 15};
static const uint8_t server_ip[] = {10, 0, 2, 2};
static const uint8_t broadcast[] = {255, 255, 255, 255, 255, 255};
static uint8_t mac[6], server_mac[6], received[ETHERNET_MAX_FRAME];
static uint16_t client_port = 49151;

static unsigned read16(const uint8_t* p) { return ((unsigned)p[0] << 8) | p[1]; }

static void write16(uint8_t* p, unsigned value)
{
    p[0] = value >> 8;
    p[1] = value;
}

static unsigned add_words(unsigned sum, const uint8_t* data, size_t size)
{
    while (size >= 2) { sum += read16(data); data += 2; size -= 2; }
    if (size) sum += (unsigned)*data << 8;
    return sum;
}

static unsigned checksum(unsigned sum)
{
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return (~sum) & 0xffff;
}

static void ethernet(uint8_t* frame, const uint8_t* destination, unsigned type)
{
    memcpy(frame, destination, 6);
    memcpy(frame + 6, mac, 6);
    write16(frame + 12, type);
}

static void send_arp(unsigned op, const uint8_t* destination, const uint8_t* target)
{
    uint8_t frame[ETH + ARP] = {0};
    ethernet(frame, destination, ETH_ARP);
    uint8_t* arp = frame + ETH;
    write16(arp, 1);
    write16(arp + 2, ETH_IP);
    arp[4] = 6;
    arp[5] = 4;
    write16(arp + 6, op);
    memcpy(arp + 8, mac, 6);
    memcpy(arp + 14, our_ip, 4);
    if (op == 2) memcpy(arp + 18, destination, 6);
    memcpy(arp + 24, target, 4);
    ne2k_send(frame, sizeof(frame));
}

static int inspect_arp(size_t size)
{
    const uint8_t* a = received + ETH;
    if (size < ETH + ARP || read16(received + 12) != ETH_ARP ||
        read16(a) != 1 || read16(a + 2) != ETH_IP || a[4] != 6 || a[5] != 4 ||
        memcmp(a + 8, received + 6, 6) || memcmp(a + 24, our_ip, 4) ||
        memcmp(a + 14, server_ip, 4)) return 0;
    if (read16(a + 6) == 1) send_arp(2, a + 8, a + 14);
    if (read16(a + 6) != 2 || memcmp(a + 18, mac, 6)) return 0;
    memcpy(server_mac, a + 8, 6);
    return 1;
}

static int find_server(void)
{
    for (unsigned attempt = 0; attempt < 2; attempt++) {
        send_arp(1, broadcast, server_ip);
        uint32_t start = pit_ticks();
        do {
            if (inspect_arp(ne2k_receive(received))) return 1;
            __asm__ volatile ("hlt");
        } while (pit_ticks() - start < WAIT_TICKS);
    }
    return 0;
}

static void send_udp(unsigned port, const uint8_t* data, size_t len)
{
    /* Una peticion de 2 + nombre + NUL + octet + NUL y respuestas ACK. */
    uint8_t frame[ETH + IP + UDP + RAMFS_NAME_MAX + 9] = {0};
    ethernet(frame, server_mac, ETH_IP);
    uint8_t* ip = frame + ETH;
    ip[0] = 0x45;
    write16(ip + 2, IP + UDP + len);
    write16(ip + 6, 0x4000); /* DF: paquetes pequenos en la red virtual. */
    ip[8] = 64;
    ip[9] = 17;
    memcpy(ip + 12, our_ip, 4);
    memcpy(ip + 16, server_ip, 4);
    write16(ip + 10, checksum(add_words(0, ip, IP)));
    uint8_t* udp = ip + IP;
    write16(udp, client_port);
    write16(udp + 2, port);
    write16(udp + 4, UDP + len);
    memcpy(udp + UDP, data, len);
    ne2k_send(frame, ETH + IP + UDP + len);
}

static size_t inspect_udp(size_t size, unsigned* port)
{
    const uint8_t* ip = received + ETH;
    if (size < ETH + IP + UDP || read16(received + 12) != ETH_IP ||
        memcmp(received, mac, 6) || memcmp(received + 6, server_mac, 6) ||
        ip[0] != 0x45 || ip[9] != 17 || (read16(ip + 6) & 0xbfff) ||
        memcmp(ip + 12, server_ip, 4) || memcmp(ip + 16, our_ip, 4) ||
        checksum(add_words(0, ip, IP))) return 0;
    unsigned total = read16(ip + 2);
    if (total < IP + UDP || total > size - ETH) return 0;
    const uint8_t* udp = ip + IP;
    unsigned length = read16(udp + 4);
    if (length != total - IP || read16(udp + 2) != client_port) return 0;
    if (read16(udp + 6) && checksum(add_words(add_words(17 + length, ip + 12, 8), udp, length))) return 0;
    *port = read16(udp);
    return length - UDP;
}

static const char* download(const char* name, char* content, size_t* amount)
{
    if (!ne2k_init(mac)) return "NE2000 PCI no disponible";
    if (!find_server()) return "el servidor local no responde a ARP";

    size_t length = strlen(name);
    uint8_t request[RAMFS_NAME_MAX + 9] = {0, TFTP_RRQ};
    memcpy(request + 2, name, length + 1);
    memcpy(request + 3 + length, "octet", 6);
    if (++client_port < 49152) client_port = 49152;
    for (unsigned attempt = 0; attempt < 2; attempt++) {
        send_udp(TFTP_PORT, request, length + 9);
        uint32_t start = pit_ticks();
        do {
            size_t size = ne2k_receive(received);
            inspect_arp(size);
            unsigned remote = 0;
            size_t bytes = inspect_udp(size, &remote);
            const uint8_t* data = received + ETH + IP + UDP;
            if (remote && bytes >= 4) {
                unsigned kind = read16(data);
                if (kind == TFTP_ERROR) return "el servidor TFTP rechazo el archivo";
                if (kind == TFTP_DATA && read16(data + 2) == 1) {
                    size_t payload = bytes - 4;
                    if (payload > RAMFS_DATA_MAX) return "el archivo supera los 256 bytes";
                    /* El limite de RAMFS es inferior al bloque TFTP de 512 bytes.
                     * Este primer bloque corto confirma que llego toda la nota. */
                    memcpy(content, data + 4, payload);
                    *amount = payload;
                    const uint8_t ack[] = {0, TFTP_ACK, 0, 1};
                    send_udp(remote, ack, sizeof(ack));
                    return 0;
                }
            }
            __asm__ volatile ("hlt");
        } while (pit_ticks() - start < WAIT_TICKS);
    }
    return "descarga incompleta: no llego un bloque TFTP valido";
}

static void report(const char* reason)
{
    console_write("ERROR: "); console_line(reason);
}

void local_download(const char* filename)
{
    size_t length = strlen(filename);
    if (!ramfs_name_valid(filename) || ramfs_parent_length(filename) || length < 5 ||
        strcmp(filename + length - 4, ".txt") || filename[0] == '.') {
        console_line("Uso: descargar nombre.txt (TFTP local)");
        return;
    }
    if (!ramfs_disk_available()) { report("falta el disco virtual"); return; }
    unsigned used = 0;
    for (size_t slot = 0; slot < RAMFS_MAX_FILES; ++slot) {
        struct ramfs_info info;
        if (ramfs_stat(slot, &info) != RAMFS_OK) continue;
        if (!strcmp(info.name, filename)) { report("ya existe el archivo local"); return; }
        used++;
    }
    if (used == RAMFS_MAX_FILES) { report("RAMFS lleno"); return; }

    char content[RAMFS_DATA_MAX];
    size_t amount;
    const char* error = download(filename, content, &amount);
    if (error) { report(error); return; }
    if (ramfs_create(filename) != RAMFS_OK) { report("no se pudo crear el archivo"); return; }
    if (ramfs_write(filename, content, amount) != RAMFS_OK || !ramfs_disk_sync()) {
        ramfs_remove(filename);
        report("no se pudo guardar la descarga; consulta diskinfo");
        return;
    }
    console_write("Descarga guardada: "); console_line(filename);
}
