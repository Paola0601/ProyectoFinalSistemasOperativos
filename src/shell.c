// Shell minima del sistema.

#include "shell.h"
#include "version.h"
#include "console.h"
#include "memory_map.h"
#include "keyboard.h"
#include "string.h"
#include "desktop.h"
#include "ramfs_disk.h"
#include "power.h"
#include "process.h"
#include "usermode.h"
#include "minios_doom.h"
#include "local_download.h"
#include "net_dns.h"
#include "net_http.h"
#include "system_ui.h"
#include "session.h"
#include "framebuffer.h"
#include "mouse.h"
#include "usb_fat.h"
#include "text_edit.h"
#include "klog.h"

static const char* history_entry(size_t offset)
{
    return session.history[(session.history_next + COMMAND_HISTORY - offset) % COMMAND_HISTORY];
}

static void remember(const char* text)
{
    const char* first = text;
    while (*first == ' ' || *first == '\t') first++;
    if (!*first || (session.history_count && strcmp(text, history_entry(1)) == 0)) return;
    size_t length = strlen(text);
    if (length >= SHELL_MAX_LINE) return;
    memcpy(session.history[session.history_next], text, length + 1);
    session.history_next = (session.history_next + 1) % COMMAND_HISTORY;
    if (session.history_count < COMMAND_HISTORY) session.history_count++;
}

const char* shell_history_recall(size_t* offset, char* draft, const char* current,
                                size_t length, int older)
{
    if (older) {
        if (*offset >= session.history_count) return 0;
        if (!*offset) {
            memcpy(draft, current, length);
            draft[length] = 0;
        }
        ++*offset;
    } else {
        if (!*offset) return 0;
        --*offset;
    }
    return *offset ? history_entry(*offset) : draft;
}

static void cmd_history(const char* args)
{
    if (*args) { console_line("Uso: history"); return; }
    for (size_t i = session.history_count; i > 0; i--) console_line(history_entry(i));
}

static char     line[SHELL_MAX_LINE];
static struct text_edit console_edit;
static uint32_t boot_mbi;

static void cmd_help(const char* arg);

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

static void cmd_doom(const char* arg)
{
    if (*arg) { console_line("Uso: doom"); return; }
    const char* error = minios_doom_play();
    vga_redraw();
    if (error) console_line(error);
}

/* Consulta nuevamente el mapa que GRUB entrego durante el arranque. */
static void cmd_meminfo(const char* arg)
{
    (void)arg;
    memory_map_print(boot_mbi);
}

static const char* const window_commands[] = {
    "echo", "clear", "info", "history", "pwd", "cd", "cp", "ls", "mkdir", "touch", "write", "append", "cat", "mv", "rm",
    "fsinfo", "diskinfo", "syncfs", "descargar", "httpget", "netinfo", "resolve", "shutdown", "reboot",
    "reloj", "config", "devices", "dmesg", "usbcat", "ps", "htop", "apps", "spawn", "wait", "ticks", "framesinfo", "paginginfo"
};
static const char* const files_commands[] = {
    "pwd", "cd", "cp", "ls", "mkdir", "touch", "write", "append", "cat", "usbcat", "mv", "rm", "fsinfo", "diskinfo", "syncfs", "edit"
};
static const char* const process_commands[] = {
    "apps", "spawn", "start", "run", "kill", "wait", "ps", "top", "htop", "ipc", "script", "tasks",
    "schedtest", "blocktest", "racetest", "deadlocktest", "userdemo"
};
static const char* const network_commands[] = {"devices", "netinfo", "resolve", "httpget", "descargar"};

static int in_list(const char* name, const char* const* list, size_t count)
{
    for (size_t i = 0; i < count; ++i) if (!strcmp(name, list[i])) return 1;
    return 0;
}

#define COUNT(list) (sizeof(list) / sizeof(*(list)))

static int available_in_window(const char* name)
{
    return in_list(name, window_commands, COUNT(window_commands)) ||
           !strcmp(name, "start") || !strcmp(name, "run") || !strcmp(name, "kill") || !strcmp(name, "help");
}

static unsigned help_group(const char* name)
{
    if (in_list(name, files_commands, COUNT(files_commands))) return 0;
    if (in_list(name, process_commands, COUNT(process_commands))) return 1;
    if (in_list(name, network_commands, COUNT(network_commands))) return 2;
    return 3;
}

static void show_help(const char* arg, int in_window)
{
    static const char* const groups[] = {"archivos", "procesos", "red", "sistema"};
    unsigned chosen = 0;
    if (*arg) {
        while (chosen < COUNT(groups) && strcmp(arg, groups[chosen])) ++chosen;
        if (chosen == COUNT(groups)) {
            console_line("Uso: help [archivos|procesos|red|sistema]");
            return;
        }
    }
    console_line(in_window ? "Comandos de la ventana:" : "Comandos disponibles:");
    for (unsigned group = 0; group < COUNT(groups); ++group) {
        if (*arg && chosen != group) continue;
        console_putc('\n');
        console_line(groups[group]);
        for (size_t i = 0; i < shell_command_count(); ++i) {
            const struct shell_command* entry = shell_command_at(i);
            if (help_group(entry->name) != group) continue;
            if (in_window && !available_in_window(entry->name)) continue;
            const char* help = entry->help;
            if (in_window && !strcmp(entry->name, "start")) help = "start snake|brick|flap abre un juego";
            if (in_window && !strcmp(entry->name, "run")) help = "run counter N | run pinky archivo.pky";
            if (in_window && !strcmp(entry->name, "htop")) help = "htop resume; htop live actualiza (q para salir)";
            if (in_window && !strcmp(entry->name, "spawn")) help = "prepara un proceso; start sin argumentos se usa en Consola";
            if (in_window && !strcmp(entry->name, "kill")) help = "termina un proceso por PID: kill PID";
            if (in_window && !strcmp(entry->name, "wait")) help = "consulta la salida del proceso: wait PID";
            console_write("  ");
            console_write(entry->name);
            console_write(" - ");
            console_line(help);
        }
    }
}

static void cmd_help(const char* arg)
{
    show_help(arg, 0);
}

static void run_pinky_console(const char* path);

static void shell_execute(char* cmdline, uint32_t* pinky_pid, int* live)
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

    int in_window = pinky_pid != 0;
    if (!strcmp(cmd, "run") && (!strcmp(arg, "pinky") || (strlen(arg) > 5 && !memcmp(arg, "pinky ", 6)))) {
        const char* path = arg + 5;
        while (*path == ' ' || *path == '\t') ++path;
        if (!*path) { console_line("Uso: run pinky archivo.pky"); return; }
        if (!in_window) run_pinky_console(path);
        else {
            *pinky_pid = process_pinky_create(path);
            if (*pinky_pid) {
                process_native_turn(*pinky_pid);
                if (!process_pinky_waiting(*pinky_pid)) *pinky_pid = 0;
            }
        }
        return;
    }
    if (in_window && !strcmp(cmd, "htop") && !strcmp(arg, "live")) { *live = 1; return; }
    if (in_window && !strcmp(cmd, "run")) { process_background_run(arg); return; }
    if (in_window && !strcmp(cmd, "kill")) { process_window_kill(arg); return; }
    if (in_window && !strcmp(cmd, "wait")) { process_window_wait(arg); return; }
    if (in_window && !strcmp(cmd, "help")) { show_help(arg, 1); return; }
    if (in_window && (!available_in_window(cmd) ||
        (!strcmp(cmd, "start") && !desktop_game_name(arg)))) {
        console_line("Usa help para ver los comandos de esta ventana.");
        return;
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

void shell_window_execute(char* command, uint32_t* pinky_pid, int* live)
{
    remember(command);
    shell_execute(command, pinky_pid, live);
}

static int console_key(void)
{
    for (;;) {
        int key = keyboard_try_getchar();
        int wheel = mouse_sample().wheel;
        if (wheel) vga_history_move(-wheel * 3);
        if (key >= 0) return key;
        __asm__ volatile ("hlt");
    }
}

/* Redibujar solo el sufijo editado para mantener el prompt y el scrollback. */
static void redraw_edit(const char* previous)
{
    size_t common = 0;
    while (previous[common] && previous[common] == line[common]) ++common;
    for (size_t n = strlen(previous); n > common; --n) console_backspace();
    console_write(line + common);
}

static int shell_read_line(int command)
{
    line[0] = 0;
    text_edit_reset(&console_edit, 0);
    int overflow = 0;
    size_t offset = 0;
    char draft[SHELL_MAX_LINE];

    console_color(VGA_LIGHT_GREEN, VGA_BLACK);
    console_write(command ? "miniOS> " : "numero> ");
    console_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_edit_caret(0);

    for (;;) {
        int c = console_key();
        if (c == KEY_PAGE_UP) { vga_history_move(20); continue; }
        if (c == KEY_PAGE_DOWN) { vga_history_move(-20); continue; }
        if (c == KEY_SCROLL_UP) { vga_history_move(1); continue; }
        if (c == KEY_SCROLL_DOWN) { vga_history_move(-1); continue; }
        if (c == KEY_HOME && !console_edit.length && command) { vga_history_top(); continue; }
        if (c == KEY_END && vga_history_viewing()) { vga_history_live(); continue; }
        if ((c == KEY_UP || c == KEY_DOWN) && vga_history_viewing()) {
            vga_history_move(c == KEY_UP ? 1 : -1);
            continue;
        }
        vga_history_live();
        if (c == KEY_COPY || c == '\n') {
            vga_edit_caret(-1);
            if (c == KEY_COPY) { console_line("^C"); return -1; }
            console_putc('\n');
            if (!overflow) return 1;
            console_line("ERROR: orden demasiado larga (maximo 127 caracteres). No se ejecuto.");
            return 0;
        }
        if (overflow) continue;
        char previous[SHELL_MAX_LINE];
        memcpy(previous, line, console_edit.length + 1);
        if (command && (c == KEY_UP || c == KEY_DOWN)) {
            const char* recalled = shell_history_recall(&offset, draft, line, console_edit.length, c == KEY_UP);
            if (!recalled) continue;
            size_t length = strlen(recalled);
            memcpy(line, recalled, length + 1);
            text_edit_reset(&console_edit, length);
        } else {
            enum text_result changed = text_edit_key(&console_edit, line, SHELL_MAX_LINE - 1, c, 0);
            if (changed == TEXT_LIMIT) { overflow = 1; continue; }
            if (changed == TEXT_IGNORED) continue;
        }
        vga_edit_caret(-1);
        redraw_edit(previous);
        vga_edit_caret(console_edit.length - console_edit.cursor);
    }
}

static void run_pinky_console(const char* path)
{
    uint32_t pid = process_pinky_create(path);
    if (!pid) return;
    process_native_turn(pid);
    while (process_pinky_waiting(pid)) {
        int result = shell_read_line(0);
        if (result < 0) { process_pinky_cancel(pid); break; }
        if (result) (void)process_pinky_input(pid, line);
    }
}

void shell_run(uint32_t mbi, int start_desktop)
{
    boot_mbi = mbi;
    static const struct shell_command builtins[] = {
        {"shutdown", "apaga QEMU: shutdown save|discard|cancel", power_shutdown},
        {"reboot", "reinicia QEMU: reboot save|discard|cancel", power_reboot},
        {"diskinfo", "muestra el estado del disco virtual y del controlador", ramfs_disk_info},
        {"syncfs", "guarda los archivos de RAMFS en el disco virtual", ramfs_disk_command},
        {"reloj", "muestra la hora del RTC", system_clock_command},
        {"config", "cambia el formato de hora y el contraste", system_config_command},
        {"netinfo", "muestra IPv4, puerta de enlace y DNS", net_info_command},
        {"httpget", "descarga un texto por HTTP en RAMFS", net_http_command},
        {"resolve", "busca la direccion IPv4 de un dominio", net_resolve_command},
        {"descargar", "guarda una nota del servidor TFTP de QEMU", local_download},
        {"usbcat", "lee texto de FAT12/FAT32: usbcat PRUEBA.TXT", usb_cat_command},
        {"dmesg", "muestra los eventos recientes del kernel", klog_command},
        {"devices", "enumera dispositivos y sus controladores", system_devices_command},
        {"history", "muestra los ultimos comandos (arriba/abajo recuperan)", cmd_history},
        {"desktop", "abre el escritorio grafico (Esc regresa)", desktop_command},
        {"userdemo", "ejecuta una demostracion ELF32 en anillo 3", usermode_command},
        {"doom", "abre Freedoom si fue incluido al arrancar", cmd_doom},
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
    if (start_desktop) desktop_command("");
    console_clear();
    console_color(VGA_LIGHT_CYAN, VGA_BLACK);
    console_line("miniOS v" MINIOS_VERSION);
    console_color(VGA_LIGHT_GREY, VGA_BLACK);
    console_line("Escribe 'help' para ver los comandos disponibles.");
    console_line("Salida anterior: RePag/AvPag, Inicio/Fin o rueda.");
    console_putc('\n');

    for (;;) {
        if (shell_read_line(1) > 0) {
            remember(line);
            shell_execute(line, 0, 0);
        }
    }
}
