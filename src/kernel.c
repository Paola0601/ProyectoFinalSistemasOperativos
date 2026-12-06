// Punto de entrada e inicializacion basica del kernel.

#include "types.h"
#include "gdt.h"
#include "idt.h"
#include "vga.h"
#include "serial.h"
#include "shell.h"
#include "memory_map.h"
#include "frames.h"
#include "paging.h"
#include "ramfs.h"
#include "ramfs_disk.h"
#include "console.h"
#include "irq.h"
#include "pit.h"
#include "scheduler.h"
#include "sync_experiment.h"
#include "deadlock_demo.h"
#include "process.h"
#include "framebuffer.h"
#include "minios_doom.h"
#include "usermode.h"
#include "boot_options.h"
#include "klog.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36D76289u

#if defined(MINIOS_TEST_TASK_CONTEXT)
void task_context_demo(void);
#elif defined(MINIOS_TEST_SCHEDULER)
void scheduler_selftest(void);
void scheduler_preemption_selftest(void);
void scheduler_memory_selftest(void);
#elif defined(MINIOS_TEST_BLOCKING)
void blocking_selftest(void);
void blocking_timer_selftest(void);
#elif defined(MINIOS_TEST_SYNC)
void semaphore_selftest(void);
#elif defined(MINIOS_TEST_DEADLOCK)
void deadlock_selftest(void);
#elif defined(MINIOS_TEST_PROCESSES)
void process_selftest(void);
#endif

void kmain(uint32_t magic, uint32_t mbi)
{
    serial_init();
    vga_init();

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
        vga_write("ERROR: el kernel no fue cargado por GRUB/Multiboot2.\n");
        serial_write("ERROR: el kernel no fue cargado por GRUB/Multiboot2.\n");
        for (;;) {
            __asm__ volatile ("hlt");
        }
    }

    klog_event("boot", "GRUB/Multiboot2 reconocido");
    gdt_init();
    idt_init();
    usermode_init();

#if defined(MINIOS_TEST_INT3)
    __asm__ volatile ("int3");
#elif defined(MINIOS_TEST_UD2)
    __asm__ volatile ("ud2");
#elif defined(MINIOS_TEST_TASK_CONTEXT)
    task_context_demo();
#elif defined(MINIOS_TEST_SCHEDULER)
    scheduler_selftest();
#endif

    // Modulo de memoria de Romina
    memory_map_print(mbi);
    if (!frames_init(mbi)) {
        console_line("ERROR: no se pudo inicializar el gestor de frames.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
#if defined(MINIOS_TEST_SCHEDULER)
    scheduler_memory_selftest();
#elif defined(MINIOS_TEST_BLOCKING)
    blocking_selftest();
#endif

    // Sistema de archivos RAMFS de Paola
    ramfs_init();
    ramfs_disk_load();
    klog_event("ramfs", ramfs_disk_available() ? "disco ATA de datos disponible" :
               "modo temporal sin disco de datos");
    if (ramfs_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudieron registrar los comandos RAMFS.");
        for (;;) {
            __asm__ volatile ("hlt");
        }
    }

    // Comandos del gestor de frames de Romina
    if (frames_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudieron registrar los comandos de frames.");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    // Preparacion y activacion de paginacion de Romina
    if (!paging_prepare()) {
        console_line("ERROR: no se pudieron preparar las tablas de paginas.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (paging_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudieron registrar comandos de paging.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (!paging_enable()) {
        console_line("ERROR: no se pudo activar la paginacion.");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    klog_event("memoria", "paginacion activa");
    if (fb_init(mbi)) {
        vga_clear();
        klog_event("video", "framebuffer activo");
    } else klog_event("video", "VGA de texto activo");
    minios_doom_mount(mbi);

    // Temporizador e interrupciones de Jose
    if (pit_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: ticks registration failed.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (scheduler_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudieron registrar los comandos de tareas.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (sync_experiment_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudo registrar racetest.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (deadlock_demo_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudo registrar deadlocktest.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    if (process_commands_init() != SHELL_REGISTER_OK) {
        console_line("ERROR: no se pudieron registrar los comandos de procesos.");
        for (;;) { __asm__ volatile ("hlt"); }
    }
    irq_init();
    __asm__ volatile ("sti" : : : "memory");
#if defined(MINIOS_TEST_SCHEDULER)
    scheduler_preemption_selftest();
#elif defined(MINIOS_TEST_BLOCKING)
    blocking_timer_selftest();
#elif defined(MINIOS_TEST_SYNC)
    semaphore_selftest();
#elif defined(MINIOS_TEST_DEADLOCK)
    deadlock_selftest();
#elif defined(MINIOS_TEST_PROCESSES)
    process_selftest();
#endif
#ifdef MINIOS_TEXT_BOOT
    shell_run(mbi, 0);
#else
    shell_run(mbi, fb_ready() && !boot_console_requested());
#endif
}
