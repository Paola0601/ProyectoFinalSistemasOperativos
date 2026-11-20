#include "paging.h"
#include "frames.h"
#include "shell.h"
#include "console.h"

#define ENTRY_COUNT 1024u
#define ADDRESS_MASK 0xFFFFF000u
/* 1 GiB de identidad para las pruebas de QEMU con hasta 256 MiB de RAM. */
#define IDENTITY_LIMIT 0x40000000u
#define STRUCTURE_LIMIT 0x00400000u

extern char __kernel_end[];

static uint32_t* directory;
static uint32_t directory_physical;
static uint32_t table_count;
static int prepared;

static void clear_page(uint32_t* page)
{
    for (uint32_t i = 0u; i < ENTRY_COUNT; ++i)
        page[i] = 0u;
}

/* Las tablas estan accesibles mediante direcciones fisicas mientras PG=0.
 * Reservamos las estructuras bajo 4 MiB para el futuro mapa identidad. */
static uint32_t allocate_structure(void)
{
    uint32_t address = frames_alloc_below(STRUCTURE_LIMIT);
    if (!address)
        return 0u;
    clear_page((uint32_t*)address);
    return address;
}

int paging_is_enabled(void)
{
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return (cr0 & 0x80000000u) != 0u;
}

/* Una entrada modificada no debe quedar obsoleta en la TLB. */
static void invalidate_virtual(uint32_t address)
{
    if (paging_is_enabled())
        __asm__ volatile ("invlpg (%0)" : : "r"(address) : "memory");
}

static void release_structures(void)
{
    if (directory) {
        for (uint32_t i = 0u; i < ENTRY_COUNT; ++i) {
            if (directory[i] & PAGING_PRESENT)
                (void)frames_free(directory[i] & ADDRESS_MASK);
        }
    }
    if (directory_physical)
        (void)frames_free(directory_physical);
    directory = 0;
    directory_physical = 0u;
    table_count = 0u;
    prepared = 0;
}

int paging_map(uint32_t virtual_address, uint32_t physical_address, uint32_t flags)
{
    if (!prepared || virtual_address == 0u ||
        (virtual_address & (PAGING_PAGE_SIZE - 1u)) ||
        (physical_address & (PAGING_PAGE_SIZE - 1u)) || !physical_address ||
        (flags & ~(PAGING_WRITE | PAGING_USER)))
        return 0;

    uint32_t pd_index = virtual_address >> 22;
    uint32_t pt_index = (virtual_address >> 12) & 0x3FFu;
    uint32_t* table;

    if (!(directory[pd_index] & PAGING_PRESENT)) {
        uint32_t table_physical = allocate_structure();
        if (!table_physical)
            return 0;
        directory[pd_index] = table_physical | PAGING_PRESENT | PAGING_WRITE |
            (flags & PAGING_USER);
        ++table_count;
    }

    table = (uint32_t*)(directory[pd_index] & ADDRESS_MASK);
    if (table[pt_index] & PAGING_PRESENT)
        return 0;
    if (flags & PAGING_USER)
        directory[pd_index] |= PAGING_USER;
    table[pt_index] = physical_address | PAGING_PRESENT |
        (flags & (PAGING_WRITE | PAGING_USER));
    invalidate_virtual(virtual_address);
    return 1;
}

int paging_lookup(uint32_t virtual_address, uint32_t* physical_address,
                  uint32_t* flags)
{
    if (!prepared || !physical_address)
        return 0;
    uint32_t pde = directory[virtual_address >> 22];
    if (!(pde & PAGING_PRESENT))
        return 0;
    uint32_t* table = (uint32_t*)(pde & ADDRESS_MASK);
    uint32_t pte = table[(virtual_address >> 12) & 0x3FFu];
    if (!(pte & PAGING_PRESENT))
        return 0;
    *physical_address = (pte & ADDRESS_MASK) |
        (virtual_address & (PAGING_PAGE_SIZE - 1u));
    if (flags)
        *flags = pte & 0xFFFu;
    return 1;
}

int paging_unmap(uint32_t virtual_address)
{
    if (!prepared || (virtual_address & (PAGING_PAGE_SIZE - 1u)) ||
        virtual_address < IDENTITY_LIMIT)
        return 0; /* No modificar el mapa de arranque. */

    uint32_t pd_index = virtual_address >> 22;
    uint32_t pde = directory[pd_index];
    if (!(pde & PAGING_PRESENT))
        return 0;
    uint32_t* table = (uint32_t*)(pde & ADDRESS_MASK);
    uint32_t pt_index = (virtual_address >> 12) & 0x3FFu;
    if (!(table[pt_index] & PAGING_PRESENT))
        return 0;
    table[pt_index] = 0u;
    invalidate_virtual(virtual_address);

    for (uint32_t i = 0u; i < ENTRY_COUNT; ++i) {
        if (table[i] & PAGING_PRESENT)
            return 1;
    }
    directory[pd_index] = 0u;
    --table_count;
    return frames_free(pde & ADDRESS_MASK);
}

int paging_prepare(void)
{
    if (prepared)
        return 1;
    if ((uint32_t)__kernel_end >= IDENTITY_LIMIT)
        return 0;
    directory_physical = allocate_structure();
    if (!directory_physical)
        return 0;
    directory = (uint32_t*)directory_physical;
    prepared = 1;

    /* Pagina cero ausente para detectar accesos nulos al activar PG.
     * VGA, codigo, datos, pila y tablas bajas quedan en identidad. */
    for (uint32_t address = PAGING_PAGE_SIZE;
         address < IDENTITY_LIMIT; address += PAGING_PAGE_SIZE) {
        if (!paging_map(address, address, PAGING_WRITE)) {
            release_structures();
            return 0;
        }
    }
    return 1;
}

int paging_enable(void)
{
    if (!prepared || !directory_physical)
        return 0;
    if (paging_is_enabled())
        return 1;

    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    if (!(cr0 & 1u))
        return 0; /* Requiere modo protegido (CR0.PE). */

    __asm__ volatile ("mov %0, %%cr3" : : "r"(directory_physical) : "memory");
    cr0 |= 0x80000000u;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
    return paging_is_enabled();
}

uint32_t paging_directory_phys(void)
{
    return prepared ? directory_physical : 0u;
}

static void cmd_paginginfo(const char* args)
{
    (void)args;
    if (!prepared) {
        console_line("[paging] Estructuras sin preparar.");
        return;
    }
    console_line(paging_is_enabled() ? "=== PAGINACION (ACTIVA) ===" :
                                    "=== PAGINACION (SIN ACTIVAR) ===");
    console_write("Directorio fisico: ");
    console_hex(directory_physical);
    console_putc('\n');
    console_write("Tablas activas: ");
    console_hex(table_count);
    console_putc('\n');
    console_line("Identidad: 0x00001000-0x3FFFFFFF; pagina cero ausente.");
    console_line(paging_is_enabled() ? "CR0.PG activado." :
                                       "CR0.PG desactivado.");
}

static void cmd_pagingtest(const char* args)
{
    (void)args;
    const uint32_t virtual_address = 0x40000000u;
    uint32_t frame = frames_alloc();
    uint32_t resolved = 0u;
    uint32_t flags = 0u;
    int ok = frame != 0u;
    int mapped = 0;

    /* Pagina cero debe permanecer ausente incluso ante mapeos explicitos. */
    if (ok)
        ok = !paging_map(0u, frame, PAGING_WRITE) &&
             !paging_lookup(0u, &resolved, &flags);

    if (ok) {
        mapped = paging_map(virtual_address, frame, PAGING_WRITE);
        ok = mapped &&
             paging_lookup(virtual_address + 123u, &resolved, &flags) &&
             resolved == frame + 123u &&
             (flags & (PAGING_PRESENT | PAGING_WRITE)) ==
                 (PAGING_PRESENT | PAGING_WRITE) &&
             !paging_map(virtual_address, frame, PAGING_WRITE);
    }
    /* Verifica una traduccion real de la MMU, no solo las entradas de tablas. */
    if (ok && mapped) {
        if (!paging_is_enabled() || frame >= IDENTITY_LIMIT) {
            ok = 0;
        } else {
            volatile uint32_t* physical_word = (volatile uint32_t*)(frame + 128u);
            volatile uint32_t* virtual_word = (volatile uint32_t*)(virtual_address + 128u);
            uint32_t original = *physical_word;
            *virtual_word = 0xC0DEF00Du;
            if (*physical_word != 0xC0DEF00Du || *virtual_word != 0xC0DEF00Du)
                ok = 0;
            *virtual_word = original;
        }
    }
    if (mapped) {
        if (!paging_unmap(virtual_address))
            ok = 0;
        if (paging_lookup(virtual_address, &resolved, &flags))
            ok = 0;
    }
    if (frame && !frames_free(frame))
        ok = 0;
    console_line(ok ? "PASS pagingtest: mapeo, consulta y desmapeo."
                    : "FAIL pagingtest: revisar estructuras de paginas.");
}

int paging_commands_init(void)
{
    static const struct shell_command commands[] = {
        {"paginginfo", "muestra directorio y estado de paginacion", cmd_paginginfo},
        {"pagingtest", "prueba mapeo con paginacion activa", cmd_pagingtest},
    };
    for (uint32_t i = 0u; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if (shell_register_command(&commands[i]) != SHELL_REGISTER_OK)
            return SHELL_REGISTER_INVALID;
    }
    return SHELL_REGISTER_OK;
}
