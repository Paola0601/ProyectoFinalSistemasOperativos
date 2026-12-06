#include "usb_fat.h"
#include "klog.h"
#include "usb_storage.h"
#include "console.h"
#include "ramfs.h"
#include "serial.h"
#include "string.h"

static struct {
    uint32_t fat, fat_size, root, root_entries, first_data, clusters, per_cluster;
    int mounted, fat32;
    const char* problem;
} volume;
static uint8_t sector[USB_SECTOR_SIZE];
static uint32_t sector_lba = ~0u;

static uint32_t read16(const uint8_t* data) { return data[0] | (uint32_t)data[1] << 8; }

static uint32_t read32(const uint8_t* data)
{
    return read16(data) | read16(data + 2) << 16;
}

static const char* failed(const char* error)
{
    volume.mounted = 0;
    sector_lba = ~0u;
    volume.problem = error;
    klog_event("usb", error);
    return error;
}

static int read_sector(uint32_t lba)
{
    if (sector_lba == lba && usb_storage_ready()) return 1;
    if (!usb_storage_read(lba, sector)) {
        failed(usb_storage_error());
        return 0;
    }
    sector_lba = lba;
    return 1;
}

static int valid_cluster(uint32_t cluster)
{
    return cluster >= 2 && cluster < volume.clusters + 2 &&
           cluster < (volume.fat32 ? 0x0ffffff0u : 0xff0u);
}

static int end_cluster(uint32_t cluster)
{
    return cluster >= (volume.fat32 ? 0x0ffffff8u : 0xff8u);
}

static int parse_volume(uint32_t start, uint32_t blocks, int partition)
{
    uint32_t cluster = sector[13], reserved = read16(sector + 14);
    uint32_t copies = sector[16], entries = read16(sector + 17);
    uint32_t total = read16(sector + 19), fat = read16(sector + 22);
    int fat32 = !entries && !fat;
    if (!total) total = read32(sector + 32);
    if (fat32) fat = read32(sector + 36);
    if ((sector[0] != 0xeb && sector[0] != 0xe9) || read16(sector + 510) != 0xaa55 ||
        read16(sector + 11) != USB_SECTOR_SIZE || !cluster || cluster > 128 ||
        (cluster & (cluster - 1)) || !reserved || !copies || copies > 2 ||
        !total || total > blocks || reserved >= total || !fat || fat > (total - reserved) / copies ||
        (!fat32 && (partition || !entries || entries > 512))) return 0;
    uint32_t root = reserved + copies * fat;
    uint32_t root_sectors = (entries + 15) / 16;
    if (root_sectors >= total - root) return 0;
    uint32_t data = root + root_sectors, clusters = (total - data) / cluster;
    unsigned active = 0;
    if (fat32) {
        uint32_t flags = read16(sector + 40);
        if (flags & 0x80) active = flags & 15;
        if (clusters < 65525 || clusters >= 0x0fffffeeu || (clusters + 129) / 128 > fat ||
            active >= copies || read16(sector + 42)) return 0;
        root = read32(sector + 44);
        if (root < 2 || root >= clusters + 2) return 0;
    } else if (!clusters || clusters >= 4085 || (clusters + 2) * 3 > fat * 1024) return 0;
    volume.fat = start + reserved + active * fat;
    volume.fat_size = fat;
    volume.root = fat32 ? root : start + root;
    volume.root_entries = entries;
    volume.first_data = start + data;
    volume.clusters = clusters;
    volume.per_cluster = cluster;
    volume.fat32 = fat32;
    return 1;
}

static const char* mount_volume(void)
{
    if (volume.mounted && usb_storage_ready()) return 0;
    volume.mounted = 0;
    sector_lba = ~0u;
    uint32_t blocks;
    if (!usb_storage_open(&blocks)) return failed(usb_storage_error());
    if (!read_sector(0)) return volume.problem;
    if (!parse_volume(0, blocks, 0)) {
        uint32_t starts[4] = {0}, sizes[4];
        if (read16(sector + 510) == 0xaa55) {
            for (unsigned i = 0; i < 4; ++i) {
                const uint8_t* p = sector + 446 + 16 * i;
                uint32_t start = read32(p + 8), size = read32(p + 12);
                if ((p[4] == 0x0b || p[4] == 0x0c) && start && start < blocks &&
                    size && size <= blocks - start) { starts[i] = start; sizes[i] = size; }
            }
        }
        int mounted = 0;
        for (unsigned i = 0; i < 4 && !mounted; ++i) {
            if (!starts[i]) continue;
            if (!read_sector(starts[i])) return volume.problem;
            mounted = parse_volume(starts[i], sizes[i], 1);
        }
        if (!mounted) return failed("Formato USB incompatible (FAT12 o FAT32)");
    }
    volume.mounted = 1;
    klog_event("usb", volume.fat32 ? "FAT32 montado en modo solo lectura" :
                                   "FAT12 montado en modo solo lectura");
    volume.problem = 0;
    return 0;
}

const char* usb_volume_status(uint32_t* pci_id)
{
    switch (uhci_probe(pci_id)) {
    case USB_EMPTY_PORTS: return "UHCI sin dispositivo";
    case USB_UNSUPPORTED_CONTROLLER: return "PCI sin sondeo USB";
    case USB_PORT_CONNECTED:
        return volume.mounted && usb_storage_ready() ? (volume.fat32 ? "FAT32 legible" : "FAT12 legible") : "UHCI conectado";
    default: return "sin controlador";
    }
}

const char* usb_volume_detail(void)
{
    switch (uhci_probe(0)) {
    case USB_NO_CONTROLLER: return "USB sin controlador";
    case USB_EMPTY_PORTS: return "USB sin dispositivo";
    case USB_UNSUPPORTED_CONTROLLER: return "Controlador USB sin soporte UHCI";
    case USB_PORT_CONNECTED:
        if (volume.mounted && usb_storage_ready()) return volume.fat32 ? "Almacenamiento USB: FAT32 solo lectura" : "Almacenamiento USB: FAT12 solo lectura";
        return "Almacenamiento USB: abre Archivos > USB";
    }
    return "";
}

static int short_char(uint8_t c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int text_entry(const uint8_t* raw, struct usb_file* entry)
{
    if (!short_char(raw[0]) || (raw[11] & 0x18) || memcmp(raw + 8, "TXT", 3)) return 0;
    unsigned n = 0;
    while (n < 8 && short_char(raw[n])) { entry->name[n] = raw[n]; ++n; }
    for (unsigned i = n; i < 8; ++i) if (raw[i] != ' ') return 0;
    memcpy(entry->name + n, ".TXT", 5);
    entry->size = read32(raw + 28);
    return 1;
}

static int same_name(const char* left, const char* right)
{
    while (*left) {
        char c = *right;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (*left++ != c) return 0;
        ++right;
    }
    return *right == 0;
}

static int next_cluster(uint32_t current, uint32_t* next);

static const char* scan(struct usb_file* entries, unsigned capacity, unsigned* count, int* more,
                       const char* name, uint32_t* cluster)
{
    const char* error = mount_volume();
    if (error) return error;
    *count = 0;
    *more = 0;
    uint32_t root = volume.root;
    /* Acotar el trabajo aun si la cadena de directorio tiene un ciclo. */
    unsigned limit = volume.fat32 ? 2048 : volume.root_entries;
    for (unsigned i = 0; i < limit; ++i) {
        uint32_t sector_index = i / 16, lba = volume.root + sector_index;
        if (volume.fat32) {
            if (i && !(i % (volume.per_cluster * 16))) {
                if (!next_cluster(root, &root)) return volume.problem;
                if (end_cluster(root)) break;
            }
            if (!valid_cluster(root)) return "Directorio FAT32 invalido";
            lba = volume.first_data + (root - 2) * volume.per_cluster + sector_index % volume.per_cluster;
        }
        if (!read_sector(lba)) return volume.problem;
        const uint8_t* raw = sector + (i % 16) * 32;
        if (!raw[0]) break;
        struct usb_file entry;
        if (!text_entry(raw, &entry)) continue;
        if (name && !same_name(entry.name, name)) continue;
        if (*count == capacity) { *more = 1; break; }
        entries[(*count)++] = entry;
        if (name) {
            *cluster = read16(raw + 26);
            if (volume.fat32) *cluster |= (read16(raw + 20) & 0x0fffu) << 16;
            return 0;
        }
        if (volume.fat32 && i + 1 == limit) *more = 1;
    }
    return name ? "Archivo USB no encontrado" : 0;
}

const char* usb_files_list(struct usb_file* entries, unsigned capacity, unsigned* count, int* more)
{
    *count = 0;
    *more = 0;
    return scan(entries, capacity, count, more, 0, 0);
}

static int next_cluster(uint32_t current, uint32_t* next)
{
    uint32_t offset = volume.fat32 ? current * 4 : current + current / 2, lba = volume.fat + offset / USB_SECTOR_SIZE;
    unsigned index = offset % USB_SECTOR_SIZE;
    if (!read_sector(lba)) return 0;
    if (volume.fat32) { *next = read32(sector + index) & 0x0fffffffu; return 1; }
    unsigned low = sector[index++];
    if (index == USB_SECTOR_SIZE) {
        if (++lba >= volume.fat + volume.fat_size || !read_sector(lba)) return 0;
        index = 0;
    }
    unsigned packed = low | (unsigned)sector[index] << 8;
    *next = current & 1 ? packed >> 4 : packed & 0xfffu;
    return 1;
}

const char* usb_file_read(const char* name, uint8_t* text, size_t capacity, size_t* size)
{
    const char* bad_chain = "Cadena FAT invalida";
    struct usb_file file;
    uint32_t cluster;
    unsigned count;
    int more;
    *size = 0;
    if (!*name) return "Indica un archivo TXT de la raiz USB";
    const char* error = scan(&file, 1, &count, &more, name, &cluster);
    if (error) return error;
    if (file.size > capacity || file.size > USB_TEXT_LIMIT)
        return "Archivo USB demasiado grande (maximo 4 KiB)";
    if (!file.size) return 0;

    uint32_t visited[USB_TEXT_LIMIT / USB_SECTOR_SIZE];
    unsigned visited_count = 0;
    if (!volume.fat32) bad_chain = "Cadena FAT12 invalida";
    size_t written = 0;
    serial_write("[usb] leyendo ");
    serial_write(file.name);
    serial_putc('\n');
    do {
        if (!valid_cluster(cluster) || visited_count == USB_TEXT_LIMIT / USB_SECTOR_SIZE)
            return bad_chain;
        for (unsigned i = 0; i < visited_count; ++i)
            if (visited[i] == cluster) return bad_chain;
        visited[visited_count++] = cluster;
        uint32_t lba = volume.first_data + (cluster - 2) * volume.per_cluster;
        for (unsigned i = 0; i < volume.per_cluster && written < file.size; ++i) {
            if (!read_sector(lba + i)) return volume.problem;
            size_t n = file.size - written;
            if (n > USB_SECTOR_SIZE) n = USB_SECTOR_SIZE;
            memcpy(text + written, sector, n);
            written += n;
        }
        if (!next_cluster(cluster, &cluster)) return volume.problem ? volume.problem : bad_chain;
    } while (written < file.size);
    if (!end_cluster(cluster)) return bad_chain;
    for (size_t i = 0; i < written; ++i)
        if ((text[i] < 32 && text[i] != '\n' && text[i] != '\r' && text[i] != '\t') || text[i] > 126)
            return "Texto USB no compatible (solo ASCII)";
    *size = written;
    return 0;
}

const char* usb_file_copy(const char* name, const uint8_t* text, size_t size)
{
    if (size > ramfs_data_limit()) return "El texto supera el limite de RAMFS";
    int result = ramfs_create(name);
    if (result == RAMFS_EXISTS) return "Ya existe en RAMFS";
    if (result != RAMFS_OK) return "No hay espacio o el nombre no es valido";
    if (ramfs_write(name, text, size) != RAMFS_OK) {
        (void)ramfs_remove(name);
        return "No se pudo copiar el archivo";
    }
    return 0;
}

void usb_cat_command(const char* args)
{
    static uint8_t text[USB_TEXT_LIMIT];
    size_t size;
    const char* error = usb_file_read(args, text, sizeof(text), &size);
    if (error) { console_write("ERROR: "); console_line(error); return; }
    for (size_t i = 0; i < size; ++i) {
        if (text[i] == '\r') {
            if (i + 1 == size || text[i + 1] != '\n') console_putc('\n');
        } else console_putc(text[i]);
    }
    if (!size || text[size - 1] != '\n') console_putc('\n');
}
