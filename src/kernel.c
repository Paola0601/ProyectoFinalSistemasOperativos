// Punto de entrada y inicializacion basica del kernel.

#include "types.h"
#include "vga.h"
#include "serial.h"

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36D76289u

static void con_write(const char* s)
{
    vga_write(s);
    serial_write(s);
}

static void con_putc(char c)
{
    vga_putc(c);
    serial_putc(c);
}

static void con_line(const char* s)
{
    con_write(s);
    con_putc('\n');
}

static void ok(const char* msg)
{
    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    con_write("[ OK ] ");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    con_line(msg);
}

static void warn(const char* msg)
{
    vga_set_color(VGA_LIGHT_RED, VGA_BLACK);
    con_write("[ !! ] ");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    con_line(msg);
}

static void con_hex(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    char buf[11];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 8; i++) {
        buf[2 + i] = digits[(value >> ((7 - i) * 4)) & 0xF];
    }
    buf[10] = '\0';
    con_write(buf);
}

static void halt_forever(void)
{
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void kmain(uint32_t magic, uint32_t mbi)
{
    serial_init();
    vga_init();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    con_line("miniOS v0.1 - Prueba de concepto (Etapa 1: arranque del kernel)");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    con_line("==============================================================");
    con_putc('\n');

    con_line("Secuencia de inicializacion:");
    ok("GRUB transfirio el control al punto de entrada _start (boot.S).");

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC) {
        warn("Magic Multiboot2 incorrecto: el kernel no fue cargado por GRUB.");
        con_line("       Deteniendo el sistema.");
        halt_forever();
    }
    ok("Firma Multiboot2 verificada (magic = 0x36D76289).");

    con_write("       Informacion Multiboot2 (mbi) en memoria: ");
    con_hex(mbi);
    con_putc('\n');

    ok("Pantalla VGA en modo texto inicializada (buffer en 0xB8000).");
    ok("Puerto serie COM1 inicializado (0x3F8).");

    con_putc('\n');
    vga_set_color(VGA_YELLOW, VGA_BLACK);
    con_line("El kernel esta en ejecucion.");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    con_line("Sistema detenido con `hlt` (no hay multitarea todavia).");

    halt_forever();
}
