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

enum usb_probe { USB_ABSENT, USB_EMPTY, USB_UNKNOWN, USB_CONNECTED };

struct pci_devices {
    uint32_t network, usb;
    enum usb_probe usb_state;
};

static enum usb_probe uhci_ports(unsigned dev, unsigned fn, uint32_t interface)
{
    uint32_t bar = pci_read(dev, fn, 0x20);
    if (interface || !(bar & 1) || (bar & ~3u) > 0xffe0u ||
        !(bar & ~3u) || !(pci_read(dev, fn, 4) & 1)) return USB_UNKNOWN;
    uint16_t io = bar & ~3u;
    uint16_t port1 = inw(io + 0x10), port2 = inw(io + 0x12);
    if (port1 == 0xffff || port2 == 0xffff) return USB_UNKNOWN;
    return (port1 | port2) & 1 ? USB_CONNECTED : USB_EMPTY;
}

static struct pci_devices detected;

static const char* usb_state(void)
{
    switch (detected.usb_state) {
    case USB_EMPTY: return "UHCI sin dispositivo";
    case USB_UNKNOWN: return "PCI sin sondeo USB";
    case USB_CONNECTED: return "UHCI conectado";
    default: return "sin controlador";
    }
}

static void scan_pci(void)
{
    detected = (struct pci_devices){0};
    for (unsigned dev = 0; dev < 32; ++dev) {
        if ((pci_read(dev, 0, 0) & 0xffff) == 0xffff) continue;
        unsigned functions = (pci_read(dev, 0, 0xc) & 0x00800000u) ? 8 : 1;
        for (unsigned fn = 0; fn < functions; ++fn) {
            uint32_t id = pci_read(dev, fn, 0);
            if ((id & 0xffff) == 0xffff) continue;
            uint32_t code = pci_read(dev, fn, 8) >> 8;
            if (code >> 8 == 0x0200 && (!detected.network || id == 0x802910ecu))
                detected.network = id;
            if (code >> 8 != 0x0c03) continue;
            enum usb_probe state = uhci_ports(dev, fn, code & 0xff);
            if (state > detected.usb_state) {
                detected.usb_state = state;
                detected.usb = id;
            }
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
    pci_console("Red: ", detected.network, ne2k_active() ? "NE2000 activo" : detected_state(detected.network));
    pci_console("USB: ", detected.usb, usb_state());
    console_line("Almacenamiento USB: sin driver");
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

void settings_draw(const struct settings_panel* panel, struct surface target)
{
    surface_fill(target, 0, 0, target.width, target.height, 0x0a1119);
    if (panel->view == SETTINGS_DEVICES) {
        device(target, 6, "Teclado", "PS/2 activo");
        device(target, 21, "Raton", mouse_state());
        device(target, 36, "Pantalla", "FB activo");
        device(target, 51, "Disco", ramfs_disk_available() ? "ATA activo" : "no disponible");
        device(target, 66, "Red", ne2k_active() ? "NE2000 activo" : detected_state(detected.network));
        device(target, 81, "USB", usb_state());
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
        button(target, 5, 77, 174, "Dispositivos");
        button(target, 5, 96, 78, "Apagar");
        button(target, 92, 96, 87, "Reiniciar");
    } else {
        surface_text(target, 5, 7, panel->view == SETTINGS_REBOOT ? "Reiniciar miniOS" : "Apagar miniOS", 1, ACCENT);
        surface_text(target, 5, 23, "Cambios en archivos y notas", 1, LABEL);
        button(target, 5, 39, 174, "Guardar y continuar");
        button(target, 5, 58, 174, "Descartar y continuar");
        button(target, 5, 77, 174, "Cancelar");
    }
    if (panel->notice) surface_text(target, 5, 120, panel->notice, 1, ACCENT);
}

void settings_click(struct settings_panel* panel, int x, int y)
{
    if (x < 5 || x >= 179) return;
    panel->notice = 0;
    if (panel->view == SETTINGS_DEVICES) {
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
        panel->view = SETTINGS_DEVICES;
    } else if (y >= 96 && y < 111 && (x < 83 || x >= 92))
        panel->view = x < 83 ? SETTINGS_SHUTDOWN : SETTINGS_REBOOT;
}
