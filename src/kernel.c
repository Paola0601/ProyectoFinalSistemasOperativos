// Punto de entrada e inicializacion basica del kernel.

#include "types.h"
#include "vga.h"
#include "serial.h"
#include "shell.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36D76289u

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

    shell_run(mbi);
}
