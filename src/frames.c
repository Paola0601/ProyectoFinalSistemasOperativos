/* Administrador de frames fisicos i386 mediante bitmaps (4 KiB por frame).
 * Solo gestiona direcciones inferiores a 4 GiB. No activa paginacion.
 */
#include "frames.h"
#include "console.h"
#include "shell.h"

#define FRAME_COUNT 1048576u
#define BITMAP_WORDS (FRAME_COUNT / 32u)
#define MB2_END 0u
#define MB2_MODULE 3u
#define MB2_MMAP 6u
#define U32_MAX 0xFFFFFFFFu
#define U64_MAX (~(uint64_t)0u)
#define PHYS_LIMIT ((uint64_t)1u << 32)

struct mb2_header {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));
struct mb2_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));
struct mb2_mmap {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
} __attribute__((packed));
struct mb2_entry {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));
struct mb2_module {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
} __attribute__((packed));

/* Definido al final del linker.ld para incluir .bss, pilas y estos bitmaps. */
extern unsigned char __kernel_end[];

/* Elegible: RAM de tipo 1 no protegida. Ocupado: asignada por este gestor. */
static uint32_t eligible[BITMAP_WORDS];
static uint32_t occupied[BITMAP_WORDS];
static uint32_t total_frames;
static uint32_t free_frames;
static uint32_t next_frame;
static int initialized;

static uint32_t bit_mask(uint32_t frame) { return 1u << (frame & 31u); }
static uint32_t bit_word(uint32_t frame) { return frame >> 5; }
static int bit_set(const uint32_t* bits, uint32_t frame)
{
    return (bits[bit_word(frame)] & bit_mask(frame)) != 0u;
}

/* Conservar exactamente el estado anterior de IF al salir de la seccion critica. */
static uint32_t lock_irq(void)
{
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) :: "memory", "cc");
    return flags;
}
static void unlock_irq(uint32_t flags)
{
    __asm__ volatile ("pushl %0; popfl" :: "r"(flags) : "memory", "cc");
}

/* Incluye solo paginas COMPLETAS dentro de un intervalo de RAM tipo 1. */
static void add_usable(uint64_t begin, uint64_t end)
{
    uint64_t first, last;
    if (begin >= PHYS_LIMIT || begin >= end) return;
    if (end > PHYS_LIMIT) end = PHYS_LIMIT;
    first = begin / FRAME_SIZE + ((begin % FRAME_SIZE) != 0u);
    last = end / FRAME_SIZE;
    for (uint32_t f = (uint32_t)first; f < (uint32_t)last; ++f) {
        eligible[bit_word(f)] |= bit_mask(f);
    }
}

/* Reserva toda pagina que TOQUE el intervalo, incluso parcialmente. */
static void exclude_interval(uint64_t begin, uint64_t end)
{
    uint64_t first, last;
    if (begin >= PHYS_LIMIT || begin >= end) return;
    if (end > PHYS_LIMIT) end = PHYS_LIMIT;
    first = begin / FRAME_SIZE;
    last = end / FRAME_SIZE + ((end % FRAME_SIZE) != 0u);
    for (uint32_t f = (uint32_t)first; (uint64_t)f < last; ++f) {
        eligible[bit_word(f)] &= ~bit_mask(f);
    }
}

/* Verifica todas las etiquetas, incluido terminador, antes de tocar bitmaps. */
static const struct mb2_mmap* find_valid_mmap(uint32_t mbi, uint32_t* total_out)
{
    const uint8_t* base;
    const struct mb2_mmap* mmap = NULL;
    uint32_t total, offset;
    if (mbi == 0u || (mbi & 7u) != 0u) return NULL;
    base = (const uint8_t*)mbi;
    total = ((const struct mb2_header*)base)->total_size;
    if (total < 16u || (total & 7u) != 0u || total > U32_MAX - mbi)
        return NULL;

    offset = 8u;
    while (offset < total) {
        const struct mb2_tag* tag;
        uint32_t remain = total - offset, padded;
        if (remain < 8u) return NULL;
        tag = (const struct mb2_tag*)(base + offset);
        if (tag->size < 8u || tag->size > remain) return NULL;
        if (tag->type == MB2_END) {
            if (tag->size != 8u || remain != 8u) return NULL;
            *total_out = total;
            return mmap;
        }
        if (tag->size > U32_MAX - 7u) return NULL;
        padded = (tag->size + 7u) & ~7u;
        if (padded > remain) return NULL;

        if (tag->type == MB2_MMAP) {
            const struct mb2_mmap* m = (const struct mb2_mmap*)tag;
            uint32_t bytes, count;
            if (mmap != NULL || tag->size < sizeof(*m)) return NULL;
            if (m->entry_size < sizeof(struct mb2_entry) ||
                (m->entry_size & 7u) != 0u) return NULL;
            bytes = tag->size - (uint32_t)sizeof(*m);
            if (bytes == 0u || (bytes % m->entry_size) != 0u) return NULL;
            count = bytes / m->entry_size;
            for (uint32_t i = 0; i < count; ++i) {
                const struct mb2_entry* e = (const struct mb2_entry*)
                    ((const uint8_t*)m + sizeof(*m) + i * m->entry_size);
                if (e->length > U64_MAX - e->base_addr) return NULL;
            }
            mmap = m;
        } else if (tag->type == MB2_MODULE) {
            const struct mb2_module* m = (const struct mb2_module*)tag;
            if (tag->size < sizeof(*m) || m->mod_start > m->mod_end)
                return NULL;
        }
        offset += padded;
    }
    return NULL;
}

int frames_init(uint32_t mbi)
{
    uint32_t mbi_total = 0u;
    const struct mb2_mmap* map;
    const uint8_t* boot;
    uint32_t offset;
    uint32_t end_of_kernel = (uint32_t)__kernel_end;
    initialized = FALSE;
    map = find_valid_mmap(mbi, &mbi_total);
    if (map == NULL || end_of_kernel < 0x100000u ||
        end_of_kernel >= U32_MAX - FRAME_SIZE)
        return FALSE;
    for (uint32_t i = 0; i < BITMAP_WORDS; ++i) {
        eligible[i] = 0u;
        occupied[i] = 0u;
    }

    /* Primera pasada: marcar RAM informada como disponible. */
    uint32_t count = (map->size - (uint32_t)sizeof(*map)) / map->entry_size;
    for (uint32_t i = 0; i < count; ++i) {
        const struct mb2_entry* e = (const struct mb2_entry*)
            ((const uint8_t*)map + sizeof(*map) + i * map->entry_size);
        if (e->type == 1u)
            add_usable(e->base_addr, e->base_addr + e->length);
    }
    /* Segunda pasada: las reservas prevalecen ante regiones solapadas. */
    for (uint32_t i = 0; i < count; ++i) {
        const struct mb2_entry* e = (const struct mb2_entry*)
            ((const uint8_t*)map + sizeof(*map) + i * map->entry_size);
        if (e->type != 1u)
            exclude_interval(e->base_addr, e->base_addr + e->length);
    }

    /* Zona baja, imagen kernel (incluido .bss y bitmap) e informacion GRUB. */
    exclude_interval(0u, 0x100000u);
    exclude_interval(0x100000u, (uint64_t)end_of_kernel);
    exclude_interval((uint64_t)mbi, (uint64_t)mbi + mbi_total);

    /* Modulos Multiboot2 externos tambien quedan protegidos. */
    boot = (const uint8_t*)mbi;
    offset = 8u;
    while (offset < mbi_total) {
        const struct mb2_tag* tag = (const struct mb2_tag*)(boot + offset);
        if (tag->type == MB2_END) break;
        if (tag->type == MB2_MODULE) {
            const struct mb2_module* m = (const struct mb2_module*)tag;
            exclude_interval(m->mod_start, m->mod_end);
        }
        offset += (tag->size + 7u) & ~7u; /* Validado previamente. */
    }

    total_frames = free_frames = 0u;
    next_frame = 0u;
    for (uint32_t f = 0; f < FRAME_COUNT; ++f) {
        if (bit_set(eligible, f)) ++total_frames;
    }
    free_frames = total_frames;
    initialized = TRUE;
    return TRUE;
}

uint32_t frames_alloc(void)
{
    uint32_t flags = lock_irq();
    if (!initialized || free_frames == 0u) {
        unlock_irq(flags);
        return 0u;
    }
    /* Busqueda circular para repartir asignaciones y evitar bucles infinitos. */
    uint32_t f = next_frame;
    for (uint32_t tries = 0u; tries < FRAME_COUNT; ++tries) {
        if (bit_set(eligible, f) && !bit_set(occupied, f)) {
            occupied[bit_word(f)] |= bit_mask(f);
            --free_frames;
            next_frame = (f + 1u) % FRAME_COUNT;
            unlock_irq(flags);
            return f * FRAME_SIZE;
        }
        f = (f + 1u) % FRAME_COUNT;
    }
    unlock_irq(flags);
    return 0u;
}

/* Busca solo frames elegibles y libres con direccion fisica < limite_exclusivo.
 * No consume temporalmente frames fuera de ese intervalo. */
uint32_t frames_alloc_below(uint32_t limite_exclusivo)
{
    uint32_t flags = lock_irq();
    if (!initialized || free_frames == 0u || limite_exclusivo <= FRAME_SIZE) {
        unlock_irq(flags);
        return 0u;
    }
    uint32_t last_frame = limite_exclusivo / FRAME_SIZE;
    if (last_frame > FRAME_COUNT)
        last_frame = FRAME_COUNT;

    for (uint32_t f = 1u; f < last_frame; ++f) {
        if (bit_set(eligible, f) && !bit_set(occupied, f)) {
            occupied[bit_word(f)] |= bit_mask(f);
            --free_frames;
            unlock_irq(flags);
            return f * FRAME_SIZE;
        }
    }
    unlock_irq(flags);
    return 0u;
}

int frames_free(uint32_t physical_address)
{
    uint32_t flags = lock_irq();
    if (!initialized || (physical_address & (FRAME_SIZE - 1u)) != 0u ||
        physical_address == 0u) {
        unlock_irq(flags);
        return FALSE;
    }
    uint32_t frame = physical_address / FRAME_SIZE;
    if (!bit_set(eligible, frame) || !bit_set(occupied, frame)) {
        unlock_irq(flags);
        return FALSE;
    }
    occupied[bit_word(frame)] &= ~bit_mask(frame);
    ++free_frames;
    next_frame = frame;  /* Facilita demostrar la reutilizacion en el test. */
    unlock_irq(flags);
    return TRUE;
}

static void cmd_framesinfo(const char* args)
{
    (void)args;
    uint32_t flags = lock_irq();
    uint32_t total = total_frames;
    uint32_t free = free_frames;
    int ready = initialized;
    unlock_irq(flags);
    if (!ready) { console_line("[frames] Gestor no inicializado."); return; }
    console_line("=== FRAMES FISICOS (4 KiB) ===");
    console_write("Total asignables: "); console_hex(total); console_putc('\n');
    console_write("Libres: "); console_hex(free); console_putc('\n');
    console_write("Ocupados: "); console_hex(total - free); console_putc('\n');
}

static void cmd_frametest(const char* args)
{
    (void)args;
    uint32_t a = frames_alloc();
    uint32_t b = frames_alloc();
    if (a == 0u || b == 0u || a == b || a < (uint32_t)__kernel_end ||
        b < (uint32_t)__kernel_end) {
        if (a != 0u) (void)frames_free(a);
        if (b != 0u && b != a) (void)frames_free(b);
        console_line("FAIL frametest: asignacion o unicidad.");
        return;
    }
    console_write("Asignados: "); console_hex(a); console_write(" y ");
    console_hex(b); console_putc('\n');
    if (frames_free(0u) != FALSE || frames_free(a + 1u) != FALSE ||
        !frames_free(a) || frames_free(a) != FALSE || !frames_free(b)) {
        console_line("FAIL frametest: liberacion o proteccion.");
        return;
    }
    console_line("PASS frametest: 2 frames distintos, liberacion y doble free rechazado.");
}

int frames_commands_init(void)
{
    static const struct shell_command commands[] = {
        {"framesinfo", "muestra frames fisicos libres y asignables", cmd_framesinfo},
        {"frametest", "prueba asignar y liberar frames", cmd_frametest},
    };
    for (uint32_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if (shell_register_command(&commands[i]) != SHELL_REGISTER_OK)
            return SHELL_REGISTER_INVALID;
    }
    return SHELL_REGISTER_OK;
}

void frames_stats(uint32_t* available, uint32_t* allocated)
{
    *available = free_frames;
    *allocated = total_frames - free_frames;
}
