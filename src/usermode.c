#include "usermode.h"
#include "console.h"
#include "frames.h"
#include "gdt.h"
#include "idt.h"
#include "irq.h"
#include "paging.h"
#include "pit.h"
#include "string.h"

enum { PAGE = PAGING_PAGE_SIZE, SLOTS = 16, STACK_SLOT = SLOTS - 1, GUARD_SLOT = STACK_SLOT - 1,
       USER_LIMIT_TICKS = 100, FAULT_BASE = 0x100, WAIT_LIMIT = 0x200 };
#define LOAD_BASE 0x40000000u
#define STACK_BASE (LOAD_BASE + STACK_SLOT * PAGE)
#define LOAD_END (LOAD_BASE + GUARD_SLOT * PAGE)
#define IDENTITY_END 0x40000000u

struct elf_header {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t size, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct elf_program {
    uint32_t type, offset, address, physical, files, memory, flags, alignment;
};
_Static_assert(sizeof(struct elf_header) == 52 && sizeof(struct elf_program) == 32, "ELF32");

struct tss32 {
    uint32_t previous, esp0, ss0;
    uint8_t rest[88];
    uint16_t trap, io_offset;
};
_Static_assert(sizeof(struct tss32) == 104, "TSS i386");

static struct tss32 tss;
static _Alignas(16) uint8_t trap_stack[16384];
static uint32_t directory, table, pages[SLOTS];
static uint32_t deadline_start, exit_code;
static int active;
extern uint64_t gdt_user_tss;
extern const uint8_t _binary_usuario_elf_start[], _binary_usuario_elf_end[];
extern void user_syscall_stub(void);
extern int user_enter(uint32_t entry, uint32_t stack, uint32_t cr3, uint32_t mode);
extern void user_return(int result) __attribute__((noreturn));

void usermode_init(void)
{
    uint32_t base = (uint32_t)&tss;
    uint32_t limit = sizeof(tss) - 1;
    tss.esp0 = (uint32_t)(trap_stack + sizeof(trap_stack));
    tss.ss0 = GDT_KERNEL_DATA;
    tss.io_offset = sizeof(tss);
    gdt_user_tss = limit | ((uint64_t)(base & 0xffffffu) << 16) |
                   ((uint64_t)0x89 << 40) | ((uint64_t)(base >> 24) << 56);
    uint16_t selector = GDT_TASK_STATE;
    __asm__ volatile ("ltr %0" :: "r"(selector) : "memory");
    idt_set_user_gate(0x80, user_syscall_stub);
}

static void release(void)
{
    for (unsigned i = 0; i < SLOTS; ++i) {
        if (pages[i]) frames_free(pages[i]);
        pages[i] = 0;
    }
    if (table) frames_free(table);
    if (directory) frames_free(directory);
    table = directory = 0;
}

static uint32_t frame(void)
{
    uint32_t address = frames_alloc_below(IDENTITY_END);
    if (address) memset((void*)address, 0, PAGE);
    return address;
}

static int allocate_page(unsigned slot, int writable)
{
    if (slot >= SLOTS || pages[slot]) return 0;
    pages[slot] = frame();
    if (!pages[slot]) return 0;
    ((uint32_t*)table)[slot] = pages[slot] | PAGING_PRESENT | PAGING_USER |
                              (writable ? PAGING_WRITE : 0);
    return 1;
}

static const char* load(uint32_t* entry)
{
    const uint8_t* image = _binary_usuario_elf_start;
    size_t bytes = _binary_usuario_elf_end - _binary_usuario_elf_start;
    struct elf_header elf;
    if (bytes < sizeof(elf)) return "ELF incompleto";
    memcpy(&elf, image, sizeof(elf));
    if (memcmp(elf.ident, "\x7f" "ELF\1\1\1", 7) || elf.type != 2 || elf.machine != 3 ||
        elf.version != 1 || elf.size != sizeof(elf) || elf.phentsize != sizeof(struct elf_program) ||
        !elf.phnum || elf.phoff > bytes || elf.phnum > (bytes - elf.phoff) / elf.phentsize)
        return "ELF32 invalido";
    directory = frame();
    table = frame();
    if (!directory || !table) return "memoria insuficiente";
    uint32_t* dest = (uint32_t*)directory;
    const uint32_t* kernel = (const uint32_t*)paging_directory_phys();
    for (unsigned i = 0; i < PAGE / sizeof(*dest); ++i) dest[i] = kernel[i] & ~PAGING_USER;
    dest[LOAD_BASE >> 22] = table | PAGING_PRESENT | PAGING_WRITE | PAGING_USER;

    int entry_in_code = 0;
    for (unsigned i = 0; i < elf.phnum; ++i) {
        struct elf_program ph;
        memcpy(&ph, image + elf.phoff + i * sizeof(ph), sizeof(ph));
        if (ph.type != 1 || !ph.memory) continue;
        if (ph.address < LOAD_BASE || ph.address >= LOAD_END || (ph.address & (PAGE - 1)) ||
            ph.memory > LOAD_END - ph.address || ph.files > ph.memory ||
            ph.offset > bytes || ph.files > bytes - ph.offset) return "segmento ELF fuera de rango";
        unsigned slot = (ph.address - LOAD_BASE) / PAGE;
        for (size_t off = 0; off < ph.memory; off += PAGE, ++slot) {
            if (!allocate_page(slot, ph.flags & 2)) return "segmentos solapados o memoria insuficiente";
            if (off < ph.files) {
                size_t remaining = ph.files - off;
                memcpy((void*)pages[slot], image + ph.offset + off, remaining < PAGE ? remaining : PAGE);
            }
        }
        if ((ph.flags & 1) && elf.entry >= ph.address && elf.entry - ph.address < ph.files)
            entry_in_code = 1;
    }
    if (!entry_in_code) return "punto de entrada fuera del codigo";
    if (!allocate_page(STACK_SLOT, 1)) return "sin pagina para la pila";
    *entry = elf.entry;
    return 0;
}

static int valid_read(uint32_t address, uint32_t size)
{
    if (!size) return 1;
    if (address < LOAD_BASE || address >= STACK_BASE + PAGE || size > STACK_BASE + PAGE - address)
        return 0;
    unsigned start = (address - LOAD_BASE) / PAGE;
    unsigned end = (address + size - 1 - LOAD_BASE) / PAGE;
    for (unsigned i = start; i <= end; ++i)
        if (!pages[i]) return 0;
    return 1;
}

int usermode_dispatch(struct interrupt_frame* f)
{
    if (!active) return 0;
    if (f->vector != 0x80) user_return(FAULT_BASE + f->vector);
    if (f->eax == 2) {
        exit_code = f->ebx;
        user_return(0);
    }
    if (f->eax != 1 || f->ecx > 128 || !valid_read(f->ebx, f->ecx)) {
        f->eax = (uint32_t)-1;
        return 1;
    }
    const uint8_t* bytes = (const uint8_t*)f->ebx;
    for (unsigned i = 0; i < f->ecx; ++i) console_putc(bytes[i]);
    f->eax = f->ecx;
    return 1;
}

void usermode_timer(void)
{
    if (active && pit_ticks() - deadline_start >= USER_LIMIT_TICKS) user_return(WAIT_LIMIT);
}

void usermode_command(const char* args)
{
    unsigned mode = 0;
    if (!strcmp(args, "fallo")) mode = 1;
    else if (!strcmp(args, "tiempo")) mode = 2;
    else if (*args) { console_line("Uso: userdemo [fallo|tiempo]"); return; }
    uint32_t entry;
    const char* error = load(&entry);
    if (error) {
        release();
        console_write("ERROR: "); console_line(error);
        return;
    }
    uint32_t flags = irq_save();
    active = 1;
    deadline_start = pit_ticks();
    int result = user_enter(entry, STACK_BASE + PAGE, directory, mode);
    active = 0;
    release();
    irq_restore(flags);
    if (!result) {
        console_write("Salida de modo usuario: "); console_hex(exit_code); console_putc('\n');
    } else if (result == WAIT_LIMIT) console_line("Tiempo limite de modo usuario");
    else {
        console_write("Fallo de modo usuario, vector "); console_hex(result - FAULT_BASE); console_putc('\n');
    }
}
