/* Raton PS/2 relativo: paquetes de 3 bytes o IntelliMouse de 4 bytes. */
#include "mouse.h"
#include "vmmouse.h"
#include "keyboard.h"
#include "io.h"
#include "irq.h"
#include "framebuffer.h"

static int available, wheel, absolute, probed;
static unsigned buttons;
static int wheel_delta;
static unsigned used;
static uint8_t packet[4];
static int x = FB_WIDTH / 2, y = FB_HEIGHT / 2;
static unsigned left_presses;
static int click_x, click_y, release_x, release_y;

static int ready_write(void)
{
    for (unsigned i = 0; i < 100000; i++)
        if (!(inb(0x64) & 2)) return 1;
    return 0;
}
static int controller(uint8_t command)
{
    if (!ready_write()) return 0;
    outb(0x64, command);
    return 1;
}
static int write_data(uint8_t data)
{
    if (!ready_write()) return 0;
    outb(0x60, data);
    return 1;
}
static int read_aux(uint8_t* data)
{
    for (unsigned i = 0; i < 100000; i++) {
        uint8_t status = inb(0x64);
        if (!(status & 1)) continue;
        if (!(status & 0x20)) { keyboard_on_irq(); continue; }
        *data = inb(0x60);
        if (status & 0xC0) return 0;
        return 1;
    }
    return 0;
}
static int device(uint8_t command)
{
    for (unsigned retry = 0; retry < 3; retry++) {
        uint8_t ack;
        if (!controller(0xD4) || !write_data(command) || !read_aux(&ack)) return 0;
        if (ack == 0xFA) return 1;
        if (ack != 0xFE) return 0;
    }
    return 0;
}
static int rate(uint8_t value) { return device(0xF3) && device(value); }
int mouse_init(void)
{
    uint8_t config = 0;
    if (!controller(0x20)) return 0;
    unsigned i;
    for (i = 0; i < 100000; i++) {
        if (inb(0x64) & 1) { config = inb(0x60); break; }
    }
    if (i == 100000) return 0;
    if (!controller(0xA8) || !controller(0x60) ||
        !write_data((config | 2) & ~0x20)) goto fail;
    if (!device(0xF6)) goto fail;
    /* Secuencia estandar que QEMU utiliza para activar IntelliMouse. */
    if (!rate(200) || !rate(100) || !rate(80) || !device(0xF2)) goto fail;
    uint8_t id;
    if (!read_aux(&id) || (id != 0 && id != 3 && id != 4)) goto fail;
    wheel = id == 3 || id == 4;
    if (!device(0xF4)) goto fail;
    available = 1;
    return 1;
fail:
    available = wheel = 0;
    controller(0xA7);
    if (controller(0x60)) write_data((config & ~2) | 0x20);
    return 0;
}
int mouse_available(void) { return available; }
int mouse_is_absolute(void) { return absolute; }

void mouse_prefer_absolute(void)
{
    uint32_t flags = irq_save();
    if (available && !probed) {
        probed = 1;
        absolute = vmmouse_enable();
        used = 0;
    }
    irq_restore(flags);
}

static void update_buttons(unsigned next)
{
    if ((next & 1) && !(buttons & 1)) {
        click_x = x;
        click_y = y;
        left_presses++;
    } else if (!(next & 1) && (buttons & 1)) {
        release_x = x;
        release_y = y;
    }
    buttons = next;
}

static void record_wheel(int delta)
{
    if (delta < -32) delta = -32;
    if (delta > 32) delta = 32;
    wheel_delta += delta;
    if (wheel_delta < -32) wheel_delta = -32;
    if (wheel_delta > 32) wheel_delta = 32;
}

static void sample_absolute(void)
{
    for (unsigned i = 0; i < 64; i++) {
        struct vmmouse_event event;
        int result = vmmouse_read(&event);
        if (result == 0) return;
        if (result < 0) {
            vmmouse_disable();
            absolute = 0;
            used = 0;
            update_buttons(0);
            return;
        }
        x = (event.x * FB_WIDTH) >> 16;
        y = (event.y * FB_HEIGHT) >> 16;
        update_buttons(event.buttons);
        record_wheel(event.wheel);
    }
}

struct mouse_state mouse_sample(void)
{
    uint32_t flags = irq_save();
    if (absolute) sample_absolute();
    struct mouse_state state = {
        .x = x, .y = y, .click_x = click_x, .click_y = click_y,
        .release_x = release_x, .release_y = release_y,
        .buttons = buttons, .left_presses = left_presses, .wheel = wheel_delta
    };
    wheel_delta = 0;
    irq_restore(flags);
    return state;
}
static void mouse_on_byte(uint8_t byte)
{
    if (!available || absolute) return;
    if (!used && !(byte & 8)) return;
    packet[used++] = byte;
    if (used < (wheel ? 4u : 3u)) return;
    used = 0;
    /* Descarta un paquete con overflow; nunca pierde alineacion por su carga. */
    if (packet[0] & 0xC0) return;
    int dx = (int)packet[1] - ((packet[0] & 0x10) ? 256 : 0);
    int dy = (int)packet[2] - ((packet[0] & 0x20) ? 256 : 0);
    x += dx; y -= dy;
    if (x < 0) x = 0;
    if (x >= FB_WIDTH) x = FB_WIDTH - 1;
    if (y < 0) y = 0;
    if (y >= FB_HEIGHT) y = FB_HEIGHT - 1;
    update_buttons(packet[0] & 7);
    if (wheel) {
        int delta = packet[3] & 0x0f;
        record_wheel(delta & 8 ? delta - 16 : delta);
    }
}
void mouse_on_irq(void)
{
    uint8_t status = inb(0x64);
    if (!(status & 1)) return;
    if (!(status & 0x20)) { keyboard_on_irq(); return; }
    uint8_t data = inb(0x60);
    if (status & 0xC0) { used = 0; return; }
    mouse_on_byte(data);
}
