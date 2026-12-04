#include "system_ui.h"
#include "console.h"
#include "io.h"
#include "mouse.h"
#include "power.h"
#include "ramfs_disk.h"
#include "session.h"
#include "string.h"

#define LABEL 0xe7e8df
#define ACCENT 0x86dbc3
#define BOX 0x263d50

static uint8_t cmos(uint8_t reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

struct rtc_time { uint8_t h, m, s, format; };

static int rtc_read(struct rtc_time* time)
{
    for (unsigned i = 0; i < 8; ++i) {
        if (cmos(0x0a) & 0x80) continue;
        struct rtc_time first = {cmos(4), cmos(2), cmos(0), cmos(0x0b)};
        if (cmos(0x0a) & 0x80) continue;
        if (first.h != cmos(4) || first.m != cmos(2) || first.s != cmos(0)) continue;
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

void system_clock(char output[12])
{
    struct rtc_time rtc;
    memcpy(output, "--:--:--", 9);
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
}

void system_clock_command(const char* args)
{
    if (*args) { console_line("Uso: reloj"); return; }
    char text[12];
    system_clock(text);
    console_write("RTC: "); console_line(text);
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
        return;
    }
    console_line("Ajuste aplicado en RAM. Usa config guardar para conservarlo.");
}

static uint32_t pci_read(unsigned dev, unsigned fn, unsigned offset)
{
    uint32_t address = 0x80000000u | (dev << 11) | (fn << 8) | offset;
    uint32_t value;
    __asm__ volatile ("outl %0, %w1" : : "a"(address), "Nd"((uint16_t)0xcf8));
    __asm__ volatile ("inl %w1, %0" : "=a"(value) : "Nd"((uint16_t)0xcfc));
    return value;
}

struct pci_devices { uint32_t network, usb; };
static struct pci_devices detected;

static void scan_pci(void)
{
    detected = (struct pci_devices){0};
    for (unsigned dev = 0; dev < 32; ++dev) {
        if ((pci_read(dev, 0, 0) & 0xffff) == 0xffff) continue;
        unsigned functions = (pci_read(dev, 0, 0xc) & 0x00800000u) ? 8 : 1;
        for (unsigned fn = 0; fn < functions; ++fn) {
            uint32_t id = pci_read(dev, fn, 0);
            if ((id & 0xffff) == 0xffff) continue;
            uint32_t code = pci_read(dev, fn, 8) >> 16;
            if (!detected.network && code == 0x0200) detected.network = id;
            if (!detected.usb && code == 0x0c03) detected.usb = id;
        }
    }
}

static const char* detected_state(uint32_t id)
{
    return id ? "sin controlador" : "no detectado";
}

static void pci_console(const char* name, uint32_t id)
{
    console_write(name);
    console_write(detected_state(id));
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
    pci_console("Red: ", detected.network);
    pci_console("USB: ", detected.usb);
}

static void button(struct surface target, int x, int y, int w, const char* label)
{
    surface_fill(target, x, y, w, 15, BOX);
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
        device(target, 66, "Red", detected_state(detected.network));
        device(target, 81, "USB", detected_state(detected.usb));
        button(target, 5, 100, 68, "Volver");
    } else if (panel->view == SETTINGS_HOME) {
        char clock[12];
        system_clock(clock);
        device(target, 7, "RTC", clock);
        button(target, 5, 20, 174, session.clock_12h ? "Formato de hora: 12h" : "Formato de hora: 24h");
        button(target, 5, 39, 174, session.high_contrast ? "Fondo: alto contraste" : "Fondo: normal");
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
    if (panel->view != SETTINGS_HOME) {
        if (y >= 77 && y < 92) panel->view = SETTINGS_HOME;
        else if ((y >= 39 && y < 54) || (y >= 58 && y < 73)) {
            const char* error = power_apply(panel->view == SETTINGS_REBOOT, y < 54);
            panel->notice = strlen(error) < 30 ? error : "Fallo; revisa diskinfo";
        }
        return;
    }
    if (y >= 20 && y < 35) session.clock_12h ^= 1;
    else if (y >= 39 && y < 54) session.high_contrast ^= 1;
    else if (y >= 58 && y < 73)
        panel->notice = ramfs_disk_sync() ? "Ajustes guardados" : "Solo RAM; revisa diskinfo";
    else if (y >= 77 && y < 92) {
        scan_pci();
        panel->view = SETTINGS_DEVICES;
    } else if (y >= 96 && y < 111 && (x < 83 || x >= 92))
        panel->view = x < 83 ? SETTINGS_SHUTDOWN : SETTINGS_REBOOT;
}
