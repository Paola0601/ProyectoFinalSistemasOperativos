// Shell minima del sistema.

#include "shell.h"
#include "version.h"
#include "console.h"
#include "memory_map.h"
#include "keyboard.h"
#include "string.h"
#include "desktop.h"
#include "ramfs_disk.h"
#include "framebuffer.h"
#include "mouse.h"

#define SHELL_MAX_LINE 128

static char     line[SHELL_MAX_LINE];
static size_t   line_len;
static uint32_t boot_mbi;

static void cmd_help(const char* arg)
{
    (void)arg;
    console_line("Comandos disponibles:");
    for (size_t i = 0; i < shell_command_count(); i++) {
        const struct shell_command* entry = shell_command_at(i);
        console_write("  ");
        console_write(entry->name);
        console_write(" - ");
        console_line(entry->help);
    }
}

static void cmd_echo(const char* arg)
{
    console_line(arg);
}

static void cmd_clear(const char* arg)
{
    (void)arg;
    console_clear();
}

static void cmd_info(const char* arg)
{
    (void)arg;
    console_line("miniOS v" MINIOS_VERSION);
    console_line("Arquitectura   : x86 (i386), 32 bits, modo protegido");
    console_line("Modo CPU       : kernel (anillo 0)");
    console_line(fb_ready() ? "Video          : framebuffer RGB de Multiboot2" :
                              "Video          : VGA modo texto 80x25 (0xB8000)");
    if (mouse_available())
        console_line(mouse_is_absolute() ? "Raton          : absoluto, VMport" :
                                           "Raton          : PS/2, IRQ12");
    console_line("Entrada        : teclado PS/2, IRQ1 (cola de entrada)");
    console_line("Salida auxiliar: puerto serie COM1 (0x3F8)");
    console_line("Bootloader     : GRUB (Multiboot2)");
    console_write("Info Multiboot2: ");
    console_hex(boot_mbi);
    console_putc('\n');
    console_line("Kernel         : cargado en 0x100000 (1 MB)");
}

/* Consulta nuevamente el mapa que GRUB entrego durante el arranque. */
static void cmd_meminfo(const char* arg)
{
    (void)arg;
    memory_map_print(boot_mbi);
}

static void shell_execute(char* cmdline)
{
    char* cmd = cmdline;
    while ((*cmd == ' ' || *cmd == '\t')) {
        cmd++;
    }
    if (*cmd == '\0') {
        return;
    }

    char* arg = cmd;
    while (*arg != '\0' && *arg != ' ' && *arg != '\t') {
        arg++;
    }
    if ((*arg == ' ' || *arg == '\t')) {
        *arg = '\0';
        arg++;
        while ((*arg == ' ' || *arg == '\t')) {
            arg++;
        }
    }

    for (size_t i = 0; i < shell_command_count(); i++) {
        const struct shell_command* entry = shell_command_at(i);
        if (strcmp(cmd, entry->name) == 0) {
            entry->handler(arg);
            return;
        }
    }
    console_write("Comando no reconocido: ");
    console_line(cmd);
    console_line("Escribe 'help' para ver los comandos disponibles.");
}

static int shell_read_line(void)
{
    line_len = 0;
    int overflow = 0;

    console_color(VGA_LIGHT_GREEN, VGA_BLACK);
    console_write("miniOS> ");
    console_color(VGA_LIGHT_GREY, VGA_BLACK);

    for (;;) {
        char c = (char)keyboard_getchar();

        if (c == '\n') {
            console_putc('\n');
            line[line_len] = '\0';
            if (overflow) {
                console_line("ERROR: orden demasiado larga (maximo 127 caracteres). No se ejecuto.");
                return 0;
            }
            return 1;
        }
        /* Tras perder un caracter, descartar hasta Enter: nunca ejecutar
         * un prefijo truncado, ni siquiera tras pulsar retroceso. */
        if (overflow) continue;
        if (c == '\b') {
            if (line_len > 0) {
                line_len--;
                console_backspace();
            }
            continue;
        }
        if (line_len < SHELL_MAX_LINE - 1) {
            line[line_len++] = c;
            console_putc(c);
        } else {
            overflow = 1;
        }
    }
}

void shell_run(uint32_t mbi)
{
    boot_mbi = mbi;
    static const struct shell_command builtins[] = {
        {"syncfs", "guarda los archivos de RAMFS en el disco virtual", ramfs_disk_command},
        {"desktop", "abre el escritorio grafico (Esc regresa)", desktop_command},
        {"help", "muestra esta ayuda", cmd_help},
        {"clear", "limpia la pantalla", cmd_clear},
        {"echo", "imprime el texto indicado (ej: echo hola mundo)", cmd_echo},
        {"info", "muestra informacion del sistema", cmd_info},
        {"meminfo", "muestra el mapa de memoria Multiboot2", cmd_meminfo},
    };
    for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
        if (shell_register_command(&builtins[i]) != SHELL_REGISTER_OK) {
            console_line("ERROR: no se pudieron registrar los comandos base.");
            return;
        }
    }
    keyboard_init();

    console_clear();
    console_color(VGA_LIGHT_CYAN, VGA_BLACK);
    console_line("miniOS v" MINIOS_VERSION);
    console_color(VGA_LIGHT_GREY, VGA_BLACK);
    console_line("Escribe 'help' para ver los comandos disponibles.");
    console_putc('\n');

    for (;;) {
        if (shell_read_line()) {
            shell_execute(line);
        }
    }
}
