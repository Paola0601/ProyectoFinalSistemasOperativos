#include "klog.h"
#include "console.h"
#include "irq.h"
#include "pit.h"
#include "string.h"

enum { KLOG_ENTRIES = 32 };
struct log_entry {
    uint32_t tick;
    char component[12], message[76];
};

static struct log_entry entries[KLOG_ENTRIES];
static unsigned next, count;

static void copy_string(char* dst, unsigned capacity, const char* src)
{
    unsigned n = 0;
    while (n + 1 < capacity && src[n]) { dst[n] = src[n]; ++n; }
    dst[n] = 0;
}

void klog_event(const char* component, const char* message)
{
    uint32_t flags = irq_save();
    struct log_entry* e = &entries[next];
    e->tick = pit_ticks();
    copy_string(e->component, sizeof(e->component), component);
    copy_string(e->message, sizeof(e->message), message);
    next = (next + 1) % KLOG_ENTRIES;
    if (count < KLOG_ENTRIES) ++count;
    irq_restore(flags);
}

static void display_tick(uint32_t tick)
{
    char digits[10];
    unsigned n = 0;
    do { digits[n++] = '0' + tick % 10; tick /= 10; } while (tick);
    while (n) console_putc(digits[--n]);
}

void klog_command(const char* args)
{
    if (*args) { console_line("Uso: dmesg"); return; }

    static struct log_entry snapshot[KLOG_ENTRIES];
    uint32_t flags = irq_save();
    unsigned length = count;
    for (unsigned n = 0; n < length; ++n)
        snapshot[n] = entries[(next + KLOG_ENTRIES - length + n) % KLOG_ENTRIES];
    irq_restore(flags);

    console_line("Registro del kernel (ticks de PIT)");
    for (unsigned n = 0; n < length; ++n) {
        const struct log_entry* entry = &snapshot[n];
        console_putc('['); display_tick(entry->tick); console_write("] ");
        console_write(entry->component); console_write(": "); console_line(entry->message);
    }
}
