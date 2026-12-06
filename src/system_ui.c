#include "system_ui.h"
#include "console.h"
#include "io.h"
#include "mouse.h"
#include "ne2k.h"
#include "pci.h"
#include "power.h"
#include "ramfs_disk.h"
#include "session.h"
#include "string.h"
#include "usb_fat.h"
#include "frames.h"
#include "paging.h"
#include "deadlock_demo.h"

#define LABEL 0xe7e8df
#define ACCENT (system_theme()->accent)

static const struct desktop_theme themes[] = {
    {"Celeste", 0x1f6974, 0x145258, 0x86dbc3, 0x304854, 0x1745b8},
    {"Morado",  0x5b397a, 0x312149, 0xdabcf4, 0x553d70, 0x553396},
    {"Rosado",  0x883b65, 0x54253e, 0xffcfe2, 0x713753, 0x922554},
    {"Verde",   0x326b51, 0x204437, 0xb6eac7, 0x365d49, 0x245e43},
};

const struct desktop_theme* system_theme(void)
{
    return &themes[session.theme];
}

static uint8_t cmos(uint8_t reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

struct rtc_time { uint8_t h, m, s, format, day, month, year, century; };

static struct rtc_time read_cmos_time(void)
{
    return (struct rtc_time){
        cmos(4), cmos(2), cmos(0), cmos(0x0b),
        cmos(7), cmos(8), cmos(9), cmos(0x32)
    };
}

static int rtc_read(struct rtc_time* time)
{
    for (unsigned i = 0; i < 8; ++i) {
        if (cmos(0x0a) & 0x80) continue;
        struct rtc_time first = read_cmos_time();
        if (cmos(0x0a) & 0x80) continue;
        struct rtc_time second = read_cmos_time();
        if ((cmos(0x0a) & 0x80) || memcmp(&first, &second, sizeof(first))) continue;
        *time = first;
        return 1;
    }
    return 0;
}

static unsigned decimal(unsigned packed, int binary)
{
    return binary ? packed : (packed >> 4) * 10 + (packed & 15);
}

static void two_digits(char* output, unsigned value)
{
    output[0] = '0' + value / 10;
    output[1] = '0' + value % 10;
}

void system_datetime(char output[12], char date[11])
{
    struct rtc_time rtc;
    memcpy(output, "--:--:--", 9);
    memcpy(date, "--/--/----", 11);
    if (!rtc_read(&rtc)) return;
    int binary = rtc.format & 4;
    unsigned h = decimal(rtc.h & 0x7f, binary);
    unsigned m = decimal(rtc.m, binary);
    unsigned s = decimal(rtc.s, binary);
    if (!(rtc.format & 2)) h = (h % 12) + ((rtc.h & 0x80) ? 12 : 0);
    if (h >= 24 || m >= 60 || s >= 60) return;
    two_digits(output, session.clock_12h ? (h + 11) % 12 + 1 : h);
    two_digits(output + 3, m);
    two_digits(output + 6, s);
    if (session.clock_12h) memcpy(output + 8, h < 12 ? " AM" : " PM", 4);
    unsigned day = decimal(rtc.day, binary), month = decimal(rtc.month, binary);
    unsigned year = decimal(rtc.year, binary), century = decimal(rtc.century, binary);
    if (day < 1 || day > 31 || month < 1 || month > 12 || year > 99) return;
    if (century < 19 || century > 99) century = 20;
    two_digits(date, day);
    two_digits(date + 3, month);
    two_digits(date + 6, century);
    two_digits(date + 8, year);
}

void system_clock_command(const char* args)
{
    if (*args) { console_line("Uso: reloj"); return; }
    char text[12], date[11];
    system_datetime(text, date);
    console_write("RTC: "); console_line(text);
    console_write("Fecha: "); console_line(date);
}

void system_config_command(const char* args)
{
    if (!strcmp(args, "hora12")) session.clock_12h = 1;
    else if (!strcmp(args, "hora24")) session.clock_12h = 0;
    else if (!strcmp(args, "contraste")) session.high_contrast = 1;
    else if (!strcmp(args, "normal")) session.high_contrast = 0;
    else if (!strcmp(args, "guardar")) { ramfs_disk_command(""); return; }
    else {
        console_line("Uso: config hora12|hora24|contraste|normal|guardar");
        console_write("Hora: "); console_line(session.clock_12h ? "12h" : "24h");
        console_write("Fondo: "); console_line(session.high_contrast ? "alto contraste" : "normal");
        console_write("Tema: "); console_line(system_theme()->name);
        return;
    }
    console_line("Ajuste aplicado en RAM. Usa config guardar para conservarlo.");
}

static uint32_t network;

static void scan_pci(void)
{
    network = 0;
    for (unsigned dev = 0; dev < 32; ++dev) {
        if ((pci_read(dev, 0, 0) & 0xffff) == 0xffff) continue;
        unsigned functions = (pci_read(dev, 0, 0xc) & 0x00800000u) ? 8 : 1;
        for (unsigned fn = 0; fn < functions; ++fn) {
            uint32_t id = pci_read(dev, fn, 0);
            if ((id & 0xffff) == 0xffff) continue;
            uint32_t code = pci_read(dev, fn, 8) >> 8;
            if (code >> 8 == 0x0200 && (!network || id == 0x802910ecu))
                network = id;
        }
    }
}

static const char* detected_state(uint32_t id)
{
    return id ? "sin controlador" : "no detectado";
}

static void pci_console(const char* name, uint32_t id, const char* state)
{
    console_write(name);
    console_write(state);
    if (id) { console_write(" PCI "); console_hex(id); }
    console_putc('\n');
}

static const char* mouse_state(void)
{
    if (!mouse_available()) return "no detectado";
    return mouse_is_absolute() ? "absoluto activo" : "PS/2 activo";
}

void system_devices_command(const char* args)
{
    if (*args) { console_line("Uso: devices"); return; }
    scan_pci();
    console_line("Teclado: PS/2 activo");
    console_write("Raton: "); console_line(mouse_state());
    console_line(fb_ready() ? "Pantalla: framebuffer activo" : "Pantalla: VGA texto activo");
    console_line(ramfs_disk_available() ? "Disco: ATA activo (ver diskinfo)" : "Disco: no disponible");
    pci_console("Red: ", network, ne2k_active() ? "NE2000 activo" : detected_state(network));
    uint32_t usb_id;
    const char* state = usb_volume_status(&usb_id);
    pci_console("USB: ", usb_id, state);
    console_line(usb_volume_detail());
}

static void button(struct surface target, int x, int y, int w, const char* label)
{
    surface_fill(target, x, y, w, 15, system_theme()->control);
    surface_text(target, x + 4, y + 4, label, 1, LABEL);
}

static void device(struct surface target, int y, const char* label, const char* state)
{
    surface_text(target, 5, y, label, 1, ACCENT);
    surface_text(target, 65, y, state, 1, LABEL);
}

static void memory_value(struct surface target, int y, const char* label, uint32_t n)
{
    char text[11];
    unsigned i = sizeof(text) - 1;
    text[i] = 0;
    do { text[--i] = '0' + n % 10; n /= 10; } while (n);
    surface_text(target, 5, y, label, 1, ACCENT);
    surface_text(target, 109, y, text + i, 1, LABEL);
}

static const char* thread_label(uint32_t tid)
{
    if (tid == 1) return "Hilo 1";
    if (tid == 2) return "Hilo 2";
    return "Nadie";
}

static void deadlock_draw(struct surface target)
{
    struct demo_snapshot snapshot;
    unsigned step, total;
    int status = deadlock_panel_current(&snapshot, &step, &total);
    surface_text(target, 5, 6, "Deadlocks", 1, ACCENT);
    button(target, 5, 20, 82, "Probar ciclo");
    button(target, 92, 20, 86, "Caso seguro");
    button(target, 5, 100, 68, "Volver");
    if (status <= 0) {
        surface_text(target, 5, 51, status < 0 ? "Demo ocupada o con error" :
                     "Elige una prueba", 1, LABEL);
        return;
    }

    static const char* const events[] = {
        "Mutex adquirido", "Espera registrada", "Mutex liberado",
        "Detector: hay ciclo", "Detector: sin ciclo", "Grupo de demo limpio"
    };
    surface_text(target, 5, 39, events[snapshot.event], 1,
                 snapshot.event == DEMO_CYCLE ? 0xfca58e : ACCENT);
    static const char* const headings[] = {"Mutex", "Propietario", "En espera"};
    static const int columns[] = {5, 48, 119};
    surface_fill(target, 4, 51, 175, 11, system_theme()->control);
    for (unsigned col = 0; col < 3; ++col)
        surface_text(target, columns[col], 53, headings[col], 1, LABEL);
    for (unsigned i = 0; i < 2; ++i) {
        int y = 66 + 11 * i;
        surface_text(target, columns[0], y, i == 0 ? "R1" : "R2", 1, ACCENT);
        surface_text(target, columns[1], y, thread_label(snapshot.owners[i]), 1, LABEL);
        surface_text(target, columns[2], y, thread_label(snapshot.waiters[i]), 1, LABEL);
    }
    if (snapshot.event == DEMO_CLEANUP)
        surface_text(target, 5, 89, "Pilas y mutex libres", 1, ACCENT);
    if (snapshot.event == DEMO_FINISHED) {
        surface_text(target, 5, 89, "Hilos terminados", 1, ACCENT);
        char count[] = {'0' + snapshot.finished, 0};
        surface_text(target, 105, 89, count, 1, LABEL);
    }
    if (step < total) button(target, 100, 100, 78, "Siguiente");
    else surface_text(target, 104, 104, "Fin de traza", 1, ACCENT);
    char position[6];
    unsigned end = 0;
    if (step >= 10) position[end++] = '0' + step / 10;
    position[end++] = '0' + step % 10;
    position[end++] = '/';
    if (total >= 10) position[end++] = '0' + total / 10;
    position[end++] = '0' + total % 10;
    position[end] = 0;
    surface_text(target, 145, 6, position, 1, LABEL);
}

void settings_draw(const struct settings_panel* panel, struct surface target)
{
    surface_fill(target, 0, 0, target.width, target.height, 0x0a1119);
    if (panel->view == SETTINGS_DEADLOCK) {
        deadlock_draw(target);
    } else if (panel->view == SETTINGS_MEMORY) {
        uint32_t available, allocated;
        frames_stats(&available, &allocated);
        surface_text(target, 5, 6, "Memoria del kernel", 1, ACCENT);
        memory_value(target, 27, "Frames libres", available);
        memory_value(target, 46, "Frames usados", allocated);
        surface_text(target, 5, 66, paging_is_enabled() ? "Paginacion activa" : "Paginacion inactiva", 1, LABEL);
        surface_text(target, 5, 83, "framesinfo / paginginfo", 1, ACCENT);
        button(target, 5, 100, 68, "Volver");
    } else if (panel->view == SETTINGS_DEVICES) {
        device(target, 6, "Teclado", "PS/2 activo");
        device(target, 21, "Raton", mouse_state());
        device(target, 36, "Pantalla", "FB activo");
        device(target, 51, "Disco", ramfs_disk_available() ? "ATA activo" : "no disponible");
        device(target, 66, "Red", ne2k_active() ? "NE2000 activo" : detected_state(network));
        device(target, 81, "USB", usb_volume_status(0));
        button(target, 5, 100, 68, "Volver");
    } else if (panel->view == SETTINGS_THEMES) {
        surface_text(target, 5, 7, "Tema del escritorio", 1, ACCENT);
        for (unsigned i = 0; i < sizeof(themes) / sizeof(*themes); ++i) {
            int y = 20 + i * 19;
            surface_fill(target, 5, y, 174, 15, themes[i].control);
            surface_text(target, 11, y + 4, themes[i].name, 1, LABEL);
            if (i == session.theme) surface_text(target, 154, y + 4, "*", 1, LABEL);
        }
        button(target, 5, 100, 68, "Volver");
    } else if (panel->view == SETTINGS_HOME) {
        char clock[12], date[11];
        system_datetime(clock, date);
        surface_text(target, 5, 7, date, 1, ACCENT);
        surface_text(target, 103, 7, clock, 1, LABEL);
        button(target, 5, 20, 174, session.clock_12h ? "Formato de hora: 12h" : "Formato de hora: 24h");
        button(target, 5, 39, 91, session.high_contrast ? "Contraste: Si" : "Contraste: No");
        button(target, 100, 39, 79, "Tema");
        button(target, 5, 58, 174, "Guardar ajustes");
        button(target, 5, 77, 91, "Dispositivos");
        button(target, 100, 77, 79, "Memoria");
        button(target, 5, 96, 78, "Apagar");
        button(target, 92, 96, 87, "Reiniciar");
        button(target, 5, 117, 87, "Deadlocks");
    } else {
        surface_text(target, 5, 7, panel->view == SETTINGS_REBOOT ? "Reiniciar miniOS" : "Apagar miniOS", 1, ACCENT);
        surface_text(target, 5, 23, "Cambios en archivos y notas", 1, LABEL);
        button(target, 5, 39, 174, "Guardar y continuar");
        button(target, 5, 58, 174, "Descartar y continuar");
        button(target, 5, 77, 174, "Cancelar");
    }
    if (panel->notice) surface_text(target, panel->view == SETTINGS_HOME ? 96 : 5, 121, panel->notice, 1, ACCENT);
}

void settings_click(struct settings_panel* panel, int x, int y)
{
    if (x < 5 || x >= 179) return;
    panel->notice = 0;
    if (panel->view == SETTINGS_DEADLOCK) {
        if (y >= 20 && y < 35 && (x < 87 || x >= 92)) deadlock_panel_run(x >= 92);
        else if (y >= 100 && y < 115) {
            if (x < 73) panel->view = SETTINGS_HOME;
            else if (x >= 100 && x < 178) deadlock_panel_next();
        }
        return;
    }
    if (panel->view == SETTINGS_DEVICES || panel->view == SETTINGS_MEMORY) {
        if (x < 73 && y >= 100 && y < 115) panel->view = SETTINGS_HOME;
        return;
    }
    if (panel->view == SETTINGS_THEMES) {
        if (x < 73 && y >= 100 && y < 115) panel->view = SETTINGS_HOME;
        if (y >= 20 && y < 92 && (y - 20) % 19 < 15) session.theme = (y - 20) / 19;
        return;
    }
    if (panel->view != SETTINGS_HOME) {
        if (y >= 77 && y < 92) panel->view = SETTINGS_HOME;
        else if ((y >= 39 && y < 54) || (y >= 58 && y < 73)) {
            const char* error = power_apply(panel->view == SETTINGS_REBOOT, y < 54);
            panel->notice = strlen(error) < 30 ? error : "Fallo; revisa diskinfo";
        }
        return;
    }
    if (y >= 20 && y < 35) session.clock_12h ^= 1;
    else if (y >= 39 && y < 54) {
        if (x >= 100) panel->view = SETTINGS_THEMES;
        else session.high_contrast ^= 1;
    }
    else if (y >= 58 && y < 73)
        panel->notice = ramfs_disk_sync() ? "Ajustes guardados" : "Solo RAM; revisa diskinfo";
    else if (y >= 77 && y < 92) {
        scan_pci();
        panel->view = x >= 100 ? SETTINGS_MEMORY : SETTINGS_DEVICES;
    } else if (y >= 117 && y < 132 && x < 92) panel->view = SETTINGS_DEADLOCK;
    else if (y >= 96 && y < 111 && (x < 83 || x >= 92))
        panel->view = x < 83 ? SETTINGS_SHUTDOWN : SETTINGS_REBOOT;
}
