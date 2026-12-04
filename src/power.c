#include "power.h"
#include "console.h"
#include "desktop.h"
#include "io.h"
#include "pit.h"
#include "ramfs_disk.h"
#include "serial.h"
#include "string.h"

#define QEMU_PM1_CONTROL 0x604
#define ACPI_SLEEP_ENABLE 0x2000

const char* power_apply(int reboot, int save)
{
    if (save) {
        if (!ramfs_disk_available()) return "Falta el disco. Cancela o elige descartar.";
        if (!desktop_store_editors()) return "No se pudo guardar una nota. Operacion cancelada.";
        if (!ramfs_disk_sync()) return ramfs_disk_status();
    }
    if (reboot) {
        unsigned attempts = 100000;
        while ((inb(0x64) & 2) && --attempts) {}
        if (!attempts) return "Controlador de reinicio ocupado";
        serial_write("[power] reinicio solicitado\n");
        outb(0x64, 0xfe);
    } else {
        uint16_t control;
        __asm__ volatile ("inw %w1, %0" : "=a"(control) : "Nd"((uint16_t)QEMU_PM1_CONTROL));
        if (control == 0xffffu) return "Apagado disponible en QEMU PC con ACPI";
        serial_write("[power] apagado solicitado\n");
        __asm__ volatile ("outw %0, %w1" : : "a"((uint16_t)ACPI_SLEEP_ENABLE),
                          "Nd"((uint16_t)QEMU_PM1_CONTROL));
    }
    uint32_t start = pit_ticks();
    while (pit_ticks() - start < 50) __asm__ volatile ("hlt");
    return "La maquina virtual no acepto la accion";
}

static void command(const char* args, int reboot)
{
    if (!strcmp(args, "cancel")) { console_line("Operacion cancelada."); return; }
    int save = !strcmp(args, "save");
    if (!save && strcmp(args, "discard")) {
        console_line(reboot ? "Uso: reboot save|discard|cancel" : "Uso: shutdown save|discard|cancel");
        return;
    }
    const char* error = power_apply(reboot, save);
    console_write("ERROR: "); console_line(error);
}
void power_shutdown(const char* args) { command(args, 0); }
void power_reboot(const char* args) { command(args, 1); }
