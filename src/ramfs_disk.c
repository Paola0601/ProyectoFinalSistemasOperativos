/* Almacen dedicado de RAMFS en el unidad secundaria del bus IDE primario. */
#include "ramfs_disk.h"
#include "klog.h"
#include "ramfs.h"
#include "console.h"
#include "io.h"
#include "string.h"
#include "session.h"
#include "pit.h"

enum {
    ATA_DATA = 0x1f0, ATA_COUNT = 0x1f2, ATA_LBA0 = 0x1f3,
    ATA_LBA1 = 0x1f4, ATA_LBA2 = 0x1f5, ATA_DEVICE = 0x1f6,
    ATA_STATUS = 0x1f7, ATA_ALT = 0x3f6,
    ATA_READ = 0x20, ATA_WRITE = 0x30, ATA_FLUSH = 0xe7,
    ATA_BUSY = 0x80, ATA_FAULT = 0x20, ATA_DRQ = 8, ATA_ERROR = 1,
    SECTOR = 512, SESSION_SECTORS = 5
};
#define CHECKPOINT_MAGIC 0x53464d52u
#define SESSION_MAGIC 0x31534553u
#define DIRECTORY_SIZE 0xffffu

/* Ambos formatos usan nombre, uint16_t de tamaño y datos en ese orden.
 * V1 conserva sus ubicaciones. V2 solo se crea en una imagen nueva. */
struct disk_layout {
    unsigned sectors, files, payload, headers[2], metadata[2];
};
static const struct disk_layout layout_v1 = {10, RAMFS_V1_FILES, RAMFS_V1_DATA_MAX,
                                             {1, 12}, {32, 37}};
static const struct disk_layout layout_v2 = {25, RAMFS_MAX_FILES, RAMFS_DATA_MAX,
                                             {1, 27}, {64, 69}};
static const struct disk_layout* layout;
#define RECORD_HEADER (RAMFS_NAME_MAX + 1 + 2)
#define CHECKPOINT_MAX (25 * SECTOR)
_Static_assert(RAMFS_MAX_FILES * (RECORD_HEADER + RAMFS_DATA_MAX) <= CHECKPOINT_MAX,
               "Catalogo ampliado demasiado grande");

struct checkpoint_header {
    uint32_t magic, generation, crc, session_magic, session_crc;
};
union saved_session {
    uint8_t bytes[SESSION_SECTORS * SECTOR];
    struct minios_session state;
};
_Static_assert(sizeof(union saved_session) == SESSION_SECTORS * SECTOR, "Sesion demasiado grande");

static const char signature_v1[] = "MINIOS-RAMFS-IMAGE-V1";
static const char signature_v2[] = "MINIOS-RAMFS-IMAGE-V2";
static uint8_t sector[SECTOR];
static uint8_t checkpoints[2][CHECKPOINT_MAX];
static unsigned active;
static uint32_t generation;
static union saved_session sessions[2];
static int available, restored, corrupt, older_copy;
static const char* problem;
static uint8_t ata_status, ata_error;
#define ATA_ERROR_REGISTER 0x1f1

static uint16_t read_word(void)
{
    uint16_t word;
    __asm__ volatile ("inw %w1, %0" : "=a"(word) : "Nd"((uint16_t)ATA_DATA));
    return word;
}

static void write_word(uint16_t word)
{
    __asm__ volatile ("outw %0, %w1" : : "a"(word), "Nd"((uint16_t)ATA_DATA));
}

static void ata_delay(void)
{
    for (unsigned i = 0; i < 4; i++) (void)inb(ATA_ALT);
}

static int ata_wait(int data_ready, int check_error)
{
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0" : "=r"(flags));
    uint32_t start = pit_ticks();
    for (unsigned i = 0; i < 200000; i++) {
        uint8_t state = inb(ATA_STATUS);
        ata_status = state;
        if (state == 0 || state == 0xff) return 0;
        if (!(state & ATA_BUSY)) {
            if (check_error && (state & (ATA_FAULT | ATA_ERROR))) {
                ata_error = inb(ATA_ERROR_REGISTER);
                return 0;
            }
            if (((state & ATA_DRQ) != 0) == data_ready) return 1;
        }
        /* Despues del arranque el PIT da hasta un segundo al disco anfitrion. */
        if ((flags & 0x200u) && i > 128) {
            if (pit_ticks() - start >= 100) return 0;
            __asm__ volatile ("hlt");
        }
    }
    return 0;
}

static int ata_begin(unsigned lba, uint8_t command)
{
    /* Seleccion fija: unidad 1 en el bus primario, nunca el disco maestro. */
    outb(ATA_DEVICE, 0xf0);
    ata_delay();
    if (!ata_wait(0, 0)) return 0;
    if (command != ATA_FLUSH) {
        outb(ATA_COUNT, 1);
        outb(ATA_LBA0, (uint8_t)lba);
        outb(ATA_LBA1, 0);
        outb(ATA_LBA2, 0);
    }
    outb(ATA_STATUS, command);
    ata_delay();
    return 1;
}

static int read_sector(unsigned lba, uint8_t* data)
{
    if (!ata_begin(lba, ATA_READ) || !ata_wait(1, 1)) return 0;
    for (unsigned i = 0; i < SECTOR; i += 2) {
        uint16_t word = read_word();
        data[i] = (uint8_t)word;
        data[i + 1] = (uint8_t)(word >> 8);
    }
    ata_delay();
    return ata_wait(0, 1);
}

static int write_sector(unsigned lba, const uint8_t* data)
{
    if (!ata_begin(lba, ATA_WRITE) || !ata_wait(1, 1)) return 0;
    for (unsigned i = 0; i < SECTOR; i += 2)
        write_word((uint16_t)(data[i] | (uint16_t)data[i + 1] << 8));
    ata_delay();
    return ata_wait(0, 1);
}

static int ata_flush(void) { return ata_begin(0, ATA_FLUSH) && ata_wait(0, 1); }

static uint32_t checksum(const uint8_t* data, size_t bytes, uint32_t version)
{
    uint32_t crc = ~version;
    for (size_t i = 0; i < bytes; i++) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

static int signed_disk(void)
{
    if (!read_sector(0, sector)) {
        problem = available ? "El disco no responde a la lectura ATA" : "Disco no presente o lectura ATA";
        return 0;
    }
    const struct disk_layout* detected = 0;
    if (!memcmp(sector, signature_v1, sizeof(signature_v1))) detected = &layout_v1;
    if (!memcmp(sector, signature_v2, sizeof(signature_v2))) detected = &layout_v2;
    if (!detected || (layout && detected != layout)) {
        problem = "Firma de disco ajena";
        return 0;
    }
    layout = detected;
    return 1;
}

static unsigned session_lba(unsigned slot) { return layout->metadata[slot]; }

static uint8_t* disk_entry(uint8_t* saved, unsigned slot)
{
    return saved + slot * (RECORD_HEADER + layout->payload);
}

static uint16_t entry_size(const uint8_t* entry)
{
    return entry[RECORD_HEADER - 2] | ((uint16_t)entry[RECORD_HEADER - 1] << 8);
}

static int valid_files(uint8_t* saved)
{
    for (unsigned i = 0; i < layout->files; ++i) {
        uint8_t* entry = disk_entry(saved, i);
        unsigned size = entry_size(entry);
        if (entry[0] && (!ramfs_name_valid((const char*)entry) ||
            (size > layout->payload && size != DIRECTORY_SIZE))) return 0;
    }
    for (unsigned i = 0; i < layout->files; ++i) {
        const char* name = (const char*)disk_entry(saved, i);
        if (!*name) continue;
        size_t parent = ramfs_parent_length(name);
        int have_parent = !parent;
        for (unsigned n = 0; n < layout->files; ++n) {
            const uint8_t* other = disk_entry(saved, n);
            if (n < i && !strcmp(name, (const char*)other)) return 0;
            if (parent && entry_size(other) == DIRECTORY_SIZE && other[parent] == 0 &&
                !memcmp(name, other, parent)) have_parent = 1;
        }
        if (!have_parent) return 0;
    }
    return 1;
}

static int read_checkpoint(unsigned slot, uint32_t* version)
{
    unsigned lba = layout->headers[slot];
    struct checkpoint_header header;
    if (!read_sector(lba, sector)) return -1;
    memcpy(&header, sector, sizeof(header));
    if (header.magic != CHECKPOINT_MAGIC) {
        for (unsigned i = 0; i < SECTOR; i++) if (sector[i]) return -1;
        return 0;
    }
    uint8_t* saved = checkpoints[slot];
    for (unsigned i = 0; i < layout->sectors; i++)
        if (!read_sector(lba + 1 + i, saved + i * SECTOR)) return -1;
    if (header.crc != checksum(saved, layout->sectors * SECTOR, header.generation) ||
        !valid_files(saved)) return -1;
    if (header.session_magic) {
        if (header.session_magic != SESSION_MAGIC) return -1;
        union saved_session* meta = &sessions[slot];
        for (unsigned i = 0; i < SESSION_SECTORS; i++)
            if (!read_sector(session_lba(slot) + i, meta->bytes + i * SECTOR)) return -1;
        if (header.session_crc != checksum(meta->bytes, sizeof(meta->bytes), header.generation) ||
            !session_valid(&meta->state)) return -1;
    }
    *version = header.generation;
    return 1;
}

void ramfs_disk_load(void)
{
    if (!signed_disk()) return;
    ramfs_set_wide(layout == &layout_v2);
    available = 1;
    uint32_t a = 0, b = 0;
    int slot_a = read_checkpoint(0, &a), slot_b = read_checkpoint(1, &b);
    int have_a = slot_a > 0, have_b = slot_b > 0;
    if (!have_a && !have_b) {
        corrupt = slot_a < 0 || slot_b < 0;
        if (corrupt) problem = "Copias corruptas; disco protegido";
        return;
    }
    older_copy = slot_a < 0 || slot_b < 0;
    active = have_b && (!have_a || (int32_t)(b - a) > 0);
    generation = active ? b : a;
    /* La longitud del padre siempre es menor que la del hijo.
       Restaurar en ese orden funciona incluso tras reutilizar slots. */
    uint8_t* saved = checkpoints[active];
    for (size_t length = 1; length <= RAMFS_NAME_MAX; length++)
        for (unsigned i = 0; i < layout->files; i++) {
            const uint8_t* entry = disk_entry(saved, i);
            if (entry_size(entry) == DIRECTORY_SIZE && strlen((const char*)entry) == length)
                ramfs_mkdir((const char*)entry);
        }
    for (unsigned i = 0; i < layout->files; i++) {
        const uint8_t* entry = disk_entry(saved, i);
        uint16_t size = entry_size(entry);
        const char* name = (const char*)entry;
        if (*name && size != DIRECTORY_SIZE && ramfs_create(name) == RAMFS_OK)
            ramfs_write(name, entry + RECORD_HEADER, size);
    }
    session = sessions[active].state;
    restored = 1;
}

int ramfs_disk_available(void) { return available; }
int ramfs_disk_restored(void) { return restored; }

int ramfs_disk_sync(void)
{
    if (!available || corrupt || !signed_disk()) return 0;
    problem = 0;
    ata_error = 0;
    unsigned next = active ^ 1;
    unsigned lba = layout->headers[next];
    uint8_t* saved = checkpoints[next];
    size_t bytes = layout->sectors * SECTOR;
    memset(saved, 0, bytes);
    for (size_t i = 0; i < layout->files; i++) {
        struct ramfs_info info;
        if (ramfs_stat(i, &info) != RAMFS_OK) continue;
        uint8_t* entry = disk_entry(saved, i);
        memcpy(entry, info.name, sizeof(info.name));
        size_t size = DIRECTORY_SIZE;
        if (!info.directory && ramfs_read(info.name, entry + RECORD_HEADER, layout->payload, &size) != RAMFS_OK) {
            problem = "Lectura de RAMFS";
            return 0;
        }
        entry[RECORD_HEADER - 2] = (uint8_t)size;
        entry[RECORD_HEADER - 1] = (uint8_t)(size >> 8);
    }
    union saved_session* meta = &sessions[next];
    memset(meta, 0, sizeof(*meta));
    meta->state = session;
    /* Todos los datos deben estar en disco antes de publicar el encabezado. */
    problem = "Escritura ATA de archivos";
    for (unsigned i = 0; i < layout->sectors; i++)
        if (!write_sector(lba + 1 + i, saved + i * SECTOR)) return 0;
    problem = "Escritura ATA de sesion";
    for (unsigned i = 0; i < SESSION_SECTORS; i++)
        if (!write_sector(session_lba(next) + i, meta->bytes + i * SECTOR)) return 0;
    problem = "Vaciado ATA de datos";
    if (!ata_flush()) return 0;
    uint32_t version = generation + 1;
    struct checkpoint_header header = {
        CHECKPOINT_MAGIC, version, checksum(saved, bytes, version),
        SESSION_MAGIC, checksum(meta->bytes, sizeof(meta->bytes), version)
    };
    memset(sector, 0, sizeof(sector));
    memcpy(sector, &header, sizeof(header));
    problem = "Escritura ATA de cabecera";
    if (!write_sector(lba, sector)) return 0;
    problem = "Vaciado ATA de cabecera";
    if (!ata_flush()) return 0;
    active = next;
    generation = version;
    klog_event("ata", "RAMFS guardado en el disco de datos");
    older_copy = 0;
    problem = 0;
    return 1;
}

const char* ramfs_disk_status(void)
{
    if (problem) return problem;
    if (older_copy) return "Copia previa recuperada";
    return available ? "Disco virtual reconocido" : "Disco no disponible";
}

void ramfs_disk_info(const char* args)
{
    if (*args) { console_line("Uso: diskinfo"); return; }
    console_line(ramfs_disk_status());
    console_write("Estado ATA: "); console_hex(ata_status);
    console_write(" | Error ATA: "); console_hex(ata_error); console_putc('\n');
}

void ramfs_disk_command(const char* args)
{
    if (*args) { console_line("Uso: syncfs"); return; }
    if (!ramfs_disk_available()) { console_line("ERROR: disco de miniOS no disponible."); return; }
    if (!ramfs_disk_sync()) {
        console_write("ERROR: fallo al guardar. Solo RAM. ");
        ramfs_disk_info("");
        return;
    }
    console_line("OK: archivos guardados en disco.");
}
