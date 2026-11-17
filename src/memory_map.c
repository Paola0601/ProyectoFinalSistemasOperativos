/* Interpretacion segura del mapa de memoria Multiboot2 (tag tipo 6). */
#include "memory_map.h"
#include "console.h"

#define MB2_TAG_END  0u
#define MB2_TAG_MMAP 6u
#define MB2_TAG_ALIGN 8u
#define UINT32_MAX_VALUE 0xFFFFFFFFu
#define UINT64_MAX_VALUE (~(uint64_t)0)

/* El arranque actual de miniOS usa i386 sin paginacion. */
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

/* Escribe un entero decimal sin depender de libc. */
static void print_decimal(uint32_t value)
{
    char buffer[10];
    uint32_t n = 0;

    if (value == 0u) {
        console_putc('0');
        return;
    }
    while (value != 0u) {
        buffer[n++] = (char)('0' + value % 10u);
        value /= 10u;
    }
    while (n != 0u) {
        console_putc(buffer[--n]);
    }
}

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

/* No leer las entradas hasta verificar sus limites y sumas de 64 bits. */
static int validate_mmap_tag(const struct mb2_mmap_tag* mmap)
{
    const uint8_t* entries;
    uint32_t entries_bytes;
    uint32_t count;
    uint64_t available_bytes = 0u;

    if (mmap->size < (uint32_t)sizeof(*mmap) ||
        mmap->entry_size < (uint32_t)sizeof(struct mb2_mmap_entry) ||
        (mmap->entry_size % MB2_TAG_ALIGN) != 0u) {
        return FALSE;
    }

    entries_bytes = mmap->size - (uint32_t)sizeof(*mmap);
    if (entries_bytes % mmap->entry_size != 0u) {
        return FALSE;  /* No aceptar entradas truncadas ni bytes sobrantes. */
    }

    entries = (const uint8_t*)mmap + sizeof(*mmap);
    count = entries_bytes / mmap->entry_size;

    for (uint32_t i = 0u; i < count; ++i) {
        const struct mb2_mmap_entry* entry =
            (const struct mb2_mmap_entry*)(entries + i * mmap->entry_size);

        /* Una region no puede terminar mas alla del rango de 64 bits. */
        if (entry->length > UINT64_MAX_VALUE - entry->base_addr) {
            return FALSE;
        }
        if (entry->type == 1u) {
            if (entry->length > UINT64_MAX_VALUE - available_bytes) {
                return FALSE;
            }
            available_bytes += entry->length;
        }
    }
    return TRUE;
}

static void print_mmap_tag(const struct mb2_mmap_tag* mmap)
{
    const uint8_t* entries = (const uint8_t*)mmap + sizeof(*mmap);
    uint32_t count = (mmap->size - (uint32_t)sizeof(*mmap)) / mmap->entry_size;
    uint32_t available_regions = 0u;
    uint64_t available_bytes = 0u;

    console_write("\n=== MAPA DE MEMORIA (MULTIBOOT2) ===\n");
    for (uint32_t i = 0u; i < count; ++i) {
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
            available_bytes += entry->length;  /* Validado previamente. */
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
    const struct mb2_mmap_tag* mmap = NULL;
    uint32_t total;
    uint32_t offset;

    if (mbi == 0u) {
        console_write("[memmap] No se recibio informacion de Multiboot2.\n");
        return;
    }
    if ((mbi % MB2_TAG_ALIGN) != 0u) {
        console_write("[memmap] Direccion Multiboot2 no alineada.\n");
        return;
    }

    info = (const struct mb2_info_header*)mbi;
    total = info->total_size;
    if (total < sizeof(*info) + sizeof(struct mb2_tag) ||
        (total % MB2_TAG_ALIGN) != 0u ||
        total > UINT32_MAX_VALUE - mbi) {
        console_write("[memmap] Bloque Multiboot2 invalido.\n");
        return;
    }

    /* Buscar el terminador incluso si ya encontramos el mapa. */
    base = (const uint8_t*)info;
    offset = (uint32_t)sizeof(*info);
    while (offset < total) {
        const struct mb2_tag* tag;
        uint32_t remaining = total - offset;
        uint32_t padded_size;

        if (remaining < sizeof(struct mb2_tag)) {
            console_write("[memmap] Bloque malformado: etiqueta truncada.\n");
            return;
        }
        tag = (const struct mb2_tag*)(base + offset);
        if (tag->size < sizeof(*tag) || tag->size > remaining) {
            console_write("[memmap] Bloque malformado: tamano de etiqueta invalido.\n");
            return;
        }
        if (tag->type == MB2_TAG_END) {
            if (tag->size != sizeof(*tag) || remaining != sizeof(*tag)) {
                console_write("[memmap] Bloque malformado: terminador invalido.\n");
                return;
            }
            if (mmap == NULL) {
                console_write("[memmap] GRUB no proporciono etiqueta de mapa de memoria.\n");
            } else {
                print_mmap_tag(mmap);  /* Se verifico tambien el terminador. */
            }
            return;
        }

        /* Evitar overflow al redondear el tamano al siguiente multiplo de 8. */
        if (tag->size > UINT32_MAX_VALUE - (MB2_TAG_ALIGN - 1u)) {
            console_write("[memmap] Bloque malformado: tamano fuera de rango.\n");
            return;
        }
        padded_size = (tag->size + (MB2_TAG_ALIGN - 1u)) & ~(MB2_TAG_ALIGN - 1u);
        if (padded_size > remaining) {
            console_write("[memmap] Bloque malformado: relleno fuera de limites.\n");
            return;
        }

        if (tag->type == MB2_TAG_MMAP) {
            if (mmap != NULL ||
                !validate_mmap_tag((const struct mb2_mmap_tag*)tag)) {
                console_write("[memmap] Bloque malformado: mapa de memoria invalido.\n");
                return;
            }
            mmap = (const struct mb2_mmap_tag*)tag;
        }
        offset += padded_size;
    }
    console_write("[memmap] Bloque malformado: falta etiqueta terminadora.\n");
}
