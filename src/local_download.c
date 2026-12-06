#include "local_download.h"
#include "console.h"
#include "net.h"
#include "pit.h"
#include "ramfs.h"
#include "ramfs_disk.h"
#include "string.h"

enum { TFTP_PORT = 69, TFTP_RRQ = 1, TFTP_DATA = 3, TFTP_ACK = 4, TFTP_ERROR = 5 };

static const char* download(const char* name, char* content, size_t* amount)
{
    struct net_peer server;
    if (!net_route(net_gateway, &server)) return "el servidor local no responde a ARP";

    size_t length = strlen(name);
    uint8_t request[RAMFS_NAME_MAX + 9] = {0, TFTP_RRQ};
    memcpy(request + 2, name, length + 1);
    memcpy(request + 3 + length, "octet", 6);
    uint16_t client_port = net_port();
    for (unsigned attempt = 0; attempt < 2; attempt++) {
        net_send_udp(&server, client_port, TFTP_PORT, request, length + 9);
        uint32_t start = pit_ticks();
        do {
            uint16_t remote;
            const uint8_t* data;
            size_t bytes = net_receive_udp(&server, client_port, &remote, &data);
            if (bytes >= 4 && remote) {
                unsigned kind = net_read16(data);
                if (kind == TFTP_ERROR) return "el servidor TFTP rechazo el archivo";
                if (kind == TFTP_DATA && net_read16(data + 2) == 1) {
                    size_t payload = bytes - 4;
                    if (payload > ramfs_data_limit()) return "el archivo supera la capacidad";
                    /* El limite de RAMFS es inferior al bloque TFTP de 512 bytes.
                     * Este primer bloque corto confirma que llego toda la nota. */
                    memcpy(content, data + 4, payload);
                    *amount = payload;
                    const uint8_t ack[] = {0, TFTP_ACK, 0, 1};
                    net_send_udp(&server, client_port, remote, ack, sizeof(ack));
                    return 0;
                }
            }
            __asm__ volatile ("hlt");
        } while (pit_ticks() - start < NET_TIMEOUT);
    }
    return "descarga incompleta: no llego un bloque TFTP valido";
}

static void report(const char* reason)
{
    console_write("ERROR: "); console_line(reason);
}

const char* download_destination(const char* filename)
{
    size_t length = strlen(filename);
    if (!ramfs_name_valid(filename) || ramfs_parent_length(filename) || length < 5 ||
        strcmp(filename + length - 4, ".txt") || filename[0] == '.')
        return "usa un nombre .txt en la raiz";
    if (!ramfs_disk_available()) return "falta el disco virtual";
    unsigned used = 0;
    for (size_t slot = 0; slot < RAMFS_MAX_FILES; ++slot) {
        struct ramfs_info info;
        if (ramfs_stat(slot, &info) != RAMFS_OK) continue;
        if (!strcmp(info.name, filename)) return "ya existe el archivo local";
        used++;
    }
    return used == ramfs_entries_limit() ? "RAMFS lleno" : 0;
}

const char* download_save(const char* filename, const void* content, size_t amount)
{
    if (ramfs_create(filename) != RAMFS_OK) return "no se pudo crear el archivo";
    if (ramfs_write(filename, content, amount) != RAMFS_OK || !ramfs_disk_sync()) {
        ramfs_remove(filename);
        return "no se pudo guardar la descarga; consulta diskinfo";
    }
    return 0;
}

void local_download(const char* filename)
{
    if (!*filename) { console_line("Uso: descargar nombre.txt (TFTP local)"); return; }
    const char* error = download_destination(filename);
    if (error) { report(error); return; }
    char content[RAMFS_DATA_MAX];
    size_t amount;
    error = net_acquire();
    if (error) { report(error); return; }
    error = download(filename, content, &amount);
    net_release();
    if (!error) error = download_save(filename, content, amount);
    if (error) { report(error); return; }
    console_write("Descarga guardada: "); console_line(filename);
}
