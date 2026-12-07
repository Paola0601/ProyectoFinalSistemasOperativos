// Teclado PS/2: IRQ1 produce caracteres, el kernel consume la cola.

#include "keyboard.h"
#include "io.h"
#include "irq.h"
#include "mouse.h"

#define KBD_DATA    0x60
#define KBD_STATUS  0x64

static int shift_pressed;
static int caps_lock, caps_key_down;

static const char keymap[128] = {
    [0x02]='1', [0x03]='2', [0x04]='3', [0x05]='4', [0x06]='5', [0x07]='6',
    [0x08]='7', [0x09]='8', [0x0A]='9', [0x0B]='0', [0x0C]='-', [0x0D]='=',
    [0x0E]='\b', [0x0F]='\t',
    [0x10]='q', [0x11]='w', [0x12]='e', [0x13]='r', [0x14]='t', [0x15]='y',
    [0x16]='u', [0x17]='i', [0x18]='o', [0x19]='p', [0x1A]='[', [0x1B]=']',
    [0x1C]='\n',
    [0x1E]='a', [0x1F]='s', [0x20]='d', [0x21]='f', [0x22]='g', [0x23]='h',
    [0x24]='j', [0x25]='k', [0x26]='l', [0x27]=';', [0x28]='\'', [0x29]='`',
    [0x2B]='\\',
    [0x2C]='z', [0x2D]='x', [0x2E]='c', [0x2F]='v', [0x30]='b', [0x31]='n',
    [0x32]='m', [0x33]=',', [0x34]='.', [0x35]='/',
    [0x39]=' ',
};

static const char keymap_shift[128] = {
    [0x02]='!', [0x03]='@', [0x04]='#', [0x05]='$', [0x06]='%', [0x07]='^',
    [0x08]='&', [0x09]='*', [0x0A]='(', [0x0B]=')', [0x0C]='_', [0x0D]='+',
    [0x0E]='\b', [0x0F]='\t',
    [0x10]='Q', [0x11]='W', [0x12]='E', [0x13]='R', [0x14]='T', [0x15]='Y',
    [0x16]='U', [0x17]='I', [0x18]='O', [0x19]='P', [0x1A]='{', [0x1B]='}',
    [0x1C]='\n',
    [0x1E]='A', [0x1F]='S', [0x20]='D', [0x21]='F', [0x22]='G', [0x23]='H',
    [0x24]='J', [0x25]='K', [0x26]='L', [0x27]=':', [0x28]='"', [0x29]='~',
    [0x2B]='|',
    [0x2C]='Z', [0x2D]='X', [0x2E]='C', [0x2F]='V', [0x30]='B', [0x31]='N',
    [0x32]='M', [0x33]='<', [0x34]='>', [0x35]='?',
    [0x39]=' ',
};

#define QUEUE_SIZE 128u
static unsigned head, tail;
static char queue[QUEUE_SIZE];
static int initialized;
static int extended;
static unsigned pause_bytes;

static int desktop_keys, control_pressed;
#ifdef MINIOS_DOOM
static int scan_mode;

void keyboard_scan_mode(int enabled)
{
    uint32_t flags = irq_save();
    scan_mode = enabled;
    tail = head;
    extended = pause_bytes = 0;
    shift_pressed = control_pressed = caps_key_down = 0;
    irq_restore(flags);
}
#endif

void keyboard_desktop_mode(int enabled)
{
    uint32_t flags = irq_save();
    desktop_keys = enabled;
    tail = head;
    irq_restore(flags);
}

static void enqueue(unsigned char key)
{
    unsigned next = (head + 1) % QUEUE_SIZE;
    if (next == tail) return;
    queue[head] = (char)key;
    head = next;
}

void keyboard_init(void)
{
    if (initialized) return;
    shift_pressed = 0;
    while (inb(KBD_STATUS) & 1) (void)inb(KBD_DATA);
    initialized = 1;
}

void keyboard_on_irq(void)
{
    uint8_t status = inb(KBD_STATUS);
    if (!(status & 1)) return;
    if (status & 0x20) { mouse_on_irq(); return; }
    uint8_t sc = inb(KBD_DATA);
    if (status & 0xC0) {
        extended = 0;
        pause_bytes = 0;
        return;
    }
#ifdef MINIOS_DOOM
    if (scan_mode) { enqueue(sc); return; }
#endif
    if (pause_bytes) { --pause_bytes; return; }
    if (sc == 0xE1) { pause_bytes = 5; return; }
    if (sc == 0xE0) { extended = 1; return; }
    if (extended) {
        extended = 0;
        if (sc == 0x1D) control_pressed |= 2;
        if (sc == 0x9D) control_pressed &= ~2;
        if (sc == 0x48) enqueue(shift_pressed ? KEY_SCROLL_UP : KEY_UP);
        if (sc == 0x50) enqueue(shift_pressed ? KEY_SCROLL_DOWN : KEY_DOWN);
        if (sc == 0x49) enqueue(KEY_PAGE_UP);
        if (sc == 0x51) enqueue(KEY_PAGE_DOWN);
        if (sc == 0x4F) enqueue(desktop_keys && shift_pressed ? KEY_SELECT_END : KEY_END);
        if (sc == 0x47) enqueue(desktop_keys && shift_pressed ? KEY_SELECT_HOME : KEY_HOME);
        {
            switch (sc) {
            case 0x4B: enqueue(shift_pressed ? KEY_SELECT_LEFT : KEY_LEFT); break;
            case 0x4D: enqueue(shift_pressed ? KEY_SELECT_RIGHT : KEY_RIGHT); break;
            case 0x53: enqueue(KEY_DELETE); break;
            }
        }
        return;
    }
    if (sc == 0x1D) { control_pressed |= 1; return; }
    if (sc == 0x9D) { control_pressed &= ~1; return; }
    if (desktop_keys && sc == 0x57) { enqueue(KEY_FULLSCREEN); return; }
    if (desktop_keys && sc == 0x3c) { enqueue(KEY_RENAME); return; }
    if (desktop_keys && sc == 0x3d) { enqueue(KEY_MOVE); return; }
    if (desktop_keys && sc == 0x3e) { enqueue(KEY_USB); return; }
    if (desktop_keys && sc == 0x3f) { enqueue(KEY_WEB_RELOAD); return; }
    if (desktop_keys && control_pressed && sc == 0x26) { enqueue(KEY_ADDRESS); return; }
    if (desktop_keys && sc == 0x01) { enqueue(27); return; }
    if (desktop_keys && control_pressed && sc == 0x1F) {
        enqueue(KEY_SAVE);
        return;
    }
    if (!desktop_keys && control_pressed && sc == 0x2e) { enqueue(KEY_COPY); return; }
    if (desktop_keys && control_pressed && !(sc & 0x80)) {
        switch (sc) {
        case 0x1e: enqueue(KEY_SELECT_ALL); return;
        case 0x2e: enqueue(shift_pressed ? KEY_TERM_COPY : KEY_COPY); return;
        case 0x2d: enqueue(KEY_CUT); return;
        case 0x2f: enqueue(shift_pressed ? KEY_TERM_PASTE : KEY_PASTE); return;
        case 0x2c: enqueue(KEY_UNDO); return;
        case 0x15: enqueue(KEY_REDO); return;
        case 0x30: enqueue(KEY_LEFT); return;
        }
    }
    unsigned make = sc & 0x7F;
    if (make == 0x2A || make == 0x36) {
        int bit = make == 0x2A ? 1 : 2;
        if (sc & 0x80) shift_pressed &= ~bit;
        else shift_pressed |= bit;
        return;
    }
    if (make == 0x3A) {
        int pressed = !(sc & 0x80);
        if (pressed && !caps_key_down) caps_lock ^= 1;
        caps_key_down = pressed;
        return;
    }
    if (sc & 0x80) return;
    char c = keymap[sc];
    int shifted = shift_pressed != 0;
    if (c >= 'a' && c <= 'z') shifted ^= caps_lock;
    if (shifted) c = keymap_shift[sc];
    if (!c) return;
    enqueue((unsigned char)c);
}

static int dequeue(void)
{
    if (head == tail) return -1;
    unsigned char c = queue[tail];
    tail = (tail + 1) % QUEUE_SIZE;
    return c;
}

int keyboard_try_getchar(void)
{
    uint32_t flags = irq_save();
    int c = dequeue();
    irq_restore(flags);
    return c;
}

int keyboard_getchar(void)
{
    uint32_t flags = irq_save();
    int c;
    while ((c = dequeue()) < 0 && (flags & 0x200)) {
        /* La consulta y el reposo son atomicos respecto a IRQ1. */
        __asm__ volatile ("sti; hlt; cli" : : : "memory");
    }
    irq_restore(flags);
    return c;
}
