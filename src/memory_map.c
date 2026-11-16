/* Interpretacion del mapa de memoria Multiboot2 (tag tipo 6). */
#include "memory_map.h"
#include "console.h"

#define MB2_TAG_END  0u
#define MB2_TAG_MMAP 6u

/* El arranque de miniOS usa Multiboot2 de 32 bits y memoria sin paginacion. */
struct mb2_info_header {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));

struct mb2_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

struct mb2_mmap_tag {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
} __attribute__((packed));

struct mb2_mmap_entry {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));

/* Escribe un entero decimal sin depender de la biblioteca estandar. */
static void print_decimal(uint32_t value)
{
    char buffer[10];
    uint32_t n = 0;

    if (value == 0) {
        console_putc('0');
        return;
    }

    while (value != 0) {
        buffer[n++] = (char)('0' + value % 10u);
        value /= 10u;
    }
    while (n != 0) {
        console_putc(buffer[--n]);
    }
}

/* Muestra las 16 cifras hexadecimales de una direccion de 64 bits. */
static void print_hex64(uint64_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    uint32_t high = (uint32_t)(value >> 32);
    uint32_t low = (uint32_t)value;
    int shift;

    console_write("0x");
    for (shift = 28; shift >= 0; shift -= 4) {
        console_putc(digits[(high >> shift) & 0xFu]);
    }
    for (shift = 28; shift >= 0; shift -= 4) {
        console_putc(digits[(low >> shift) & 0xFu]);
    }
}

static const char* memory_type_name(uint32_t type)
{
    switch (type) {
    case 1u: return "DISPONIBLE";
    case 2u: return "RESERVADA";
    case 3u: return "ACPI RECUPERABLE";
    case 4u: return "ACPI NVS";
    case 5u: return "MEMORIA DEFECTUOSA";
    default: return "OTRO TIPO";
    }
}

static void print_mmap_tag(const struct mb2_mmap_tag* mmap)
{
    const uint8_t* entries = (const uint8_t*)mmap + sizeof(*mmap);
    uint32_t count;
    uint32_t i;
    uint32_t available_regions = 0;
    uint64_t available_bytes = 0;

    if (mmap->size < sizeof(*mmap) ||
        mmap->entry_size < sizeof(struct mb2_mmap_entry)) {
        console_write("[memmap] Etiqueta de mapa de memoria invalida.\n");
        return;
    }

    /* entry_size puede ser mayor que la estructura minima: respetarlo. */
    count = (mmap->size - (uint32_t)sizeof(*mmap)) / mmap->entry_size;
    console_write("\n=== MAPA DE MEMORIA (MULTIBOOT2) ===\n");

    for (i = 0; i < count; ++i) {
        const struct mb2_mmap_entry* entry =
            (const struct mb2_mmap_entry*)(entries + i * mmap->entry_size);

        console_write("Region ");
        print_decimal(i + 1u);
        console_write(": inicio=");
        print_hex64(entry->base_addr);
        console_write(" tamano=");
        print_hex64(entry->length);
        console_write(" tipo=");
        console_write(memory_type_name(entry->type));
        console_write("\n");

        if (entry->type == 1u) {
            ++available_regions;
            available_bytes += entry->length;
        }
    }

    console_write("Total de regiones: ");
    print_decimal(count);
    console_write(" | Regiones disponibles: ");
    print_decimal(available_regions);
    console_write("\nRAM reportada disponible (bytes): ");
    print_hex64(available_bytes);
    console_write("\nNOTA: disponible no significa libre para asignar: reservar kernel y modulos.\n\n");
}

void memory_map_print(uint32_t mbi)
{
    const struct mb2_info_header* info;
    const uint8_t* base;
    uint32_t offset;
    uint32_t total;

    if (mbi == 0u) {
        console_write("[memmap] No se recibio informacion de Multiboot2.\n");
        return;
    }

    info = (const struct mb2_info_header*)mbi;
    total = info->total_size;

    /* Comprobar tamanos antes de avanzar por los tags. */
    if (total < sizeof(*info) + sizeof(struct mb2_tag) ||
        total > (0xFFFFFFFFu - mbi)) {
        console_write("[memmap] Bloque Multiboot2 invalido.\n");
        return;
    }

    base = (const uint8_t*)info;
    offset = (uint32_t)sizeof(*info);

    while (offset <= total - (uint32_t)sizeof(struct mb2_tag)) {
        const struct mb2_tag* tag = (const struct mb2_tag*)(base + offset);
        uint32_t padded_size;

        if (tag->size < sizeof(*tag) || tag->size > total - offset) {
            console_write("[memmap] Tamano de etiqueta invalido.\n");
            return;
        }

        if (tag->type == MB2_TAG_END) {
            break;
        }

        if (tag->type == MB2_TAG_MMAP) {
            print_mmap_tag((const struct mb2_mmap_tag*)tag);
            return;
        }

        /* Cada etiqueta Multiboot2 comienza alineada a 8 bytes. */
        if (tag->size > 0xFFFFFFFFu - 7u) {
            console_write("[memmap] Tamano de etiqueta fuera de rango.\n");
            return;
        }
        padded_size = (tag->size + 7u) & ~7u;
        if (padded_size > total - offset) {
            break;
        }
        offset += padded_size;
    }

    console_write("[memmap] GRUB no proporciono etiqueta de mapa de memoria.\n");
}
