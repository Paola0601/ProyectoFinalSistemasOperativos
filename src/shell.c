// Shell minima del sistema.

#include "shell.h"
#include "vga.h"
#include "serial.h"
#include "keyboard.h"
#include "string.h"

#define SHELL_MAX_LINE 128

static char     line[SHELL_MAX_LINE];
static size_t   line_len;
static uint32_t boot_mbi;

static void con_putc(char c)
{
    vga_putc(c);
    serial_putc(c);
}

static void con_write(const char* s)
{
    vga_write(s);
    serial_write(s);
}

static void con_line(const char* s)
{
    con_write(s);
    con_putc('\n');
}

static void con_backspace(void)
{
    vga_backspace();
    serial_write("\b \b");
}

static void con_clear(void)
{
    vga_clear();
    serial_write("\x1B[2J\x1B[H");
}

static void con_color(enum vga_color fg, enum vga_color bg)
{
    vga_set_color(fg, bg);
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

static void cmd_help(void)
{
    con_line("Comandos disponibles:");
    con_line("  help   - muestra esta ayuda");
    con_line("  clear  - limpia la pantalla");
    con_line("  echo   - imprime el texto indicado (ej: echo hola mundo)");
    con_line("  info   - muestra informacion del sistema");
}

static void cmd_echo(const char* arg)
{
    con_line(arg);
}

static void cmd_clear(void)
{
    con_clear();
}

static void cmd_info(void)
{
    con_line("miniOS v0.2");
    con_line("Arquitectura   : x86 (i386), 32 bits, modo protegido");
    con_line("Modo CPU       : kernel (anillo 0)");
    con_line("Video          : VGA modo texto 80x25 (0xB8000)");
    con_line("Entrada        : teclado PS/2, polling (sin interrupciones)");
    con_line("Salida auxiliar: puerto serie COM1 (0x3F8)");
    con_line("Bootloader     : GRUB (Multiboot2)");
    con_write("Info Multiboot2: ");
    con_hex(boot_mbi);
    con_putc('\n');
    con_line("Kernel         : cargado en 0x100000 (1 MB)");
}

static void shell_execute(char* cmdline)
{
    char* cmd = cmdline;
    while (*cmd == ' ') {
        cmd++;
    }
    if (*cmd == '\0') {
        return;
    }

    char* arg = cmd;
    while (*arg != '\0' && *arg != ' ') {
        arg++;
    }
    if (*arg == ' ') {
        *arg = '\0';
        arg++;
        while (*arg == ' ') {
            arg++;
        }
    }

    if (strcmp(cmd, "help") == 0) {
        cmd_help();
    } else if (strcmp(cmd, "clear") == 0) {
        cmd_clear();
    } else if (strcmp(cmd, "echo") == 0) {
        cmd_echo(arg);
    } else if (strcmp(cmd, "info") == 0) {
        cmd_info();
    } else {
        con_write("Comando no reconocido: ");
        con_line(cmd);
        con_line("Escribe 'help' para ver los comandos disponibles.");
    }
}

static void shell_read_line(void)
{
    line_len = 0;

    con_color(VGA_LIGHT_GREEN, VGA_BLACK);
    con_write("miniOS> ");
    con_color(VGA_LIGHT_GREY, VGA_BLACK);

    for (;;) {
        char c = (char)keyboard_getchar();

        if (c == '\n') {
            con_putc('\n');
            line[line_len] = '\0';
            return;
        }
        if (c == '\b') {
            if (line_len > 0) {
                line_len--;
                con_backspace();
            }
            continue;
        }
        if (line_len < SHELL_MAX_LINE - 1) {
            line[line_len++] = c;
            con_putc(c);
        }
    }
}

void shell_run(uint32_t mbi)
{
    boot_mbi = mbi;
    keyboard_init();

    con_clear();
    con_color(VGA_LIGHT_CYAN, VGA_BLACK);
    con_line("miniOS v0.2");
    con_color(VGA_LIGHT_GREY, VGA_BLACK);
    con_line("Escribe 'help' para ver los comandos disponibles.");
    con_putc('\n');

    for (;;) {
        shell_read_line();
        shell_execute(line);
    }
}
