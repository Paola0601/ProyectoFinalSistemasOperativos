#include "pit.h"
#include "io.h"
#include "console.h"
#include "shell.h"

static volatile uint32_t ticks;

void pit_init(void)
{
    ticks = 0;
    outb(0x43, 0x34);
    outb(0x40, (uint8_t)PIT_DIVISOR);
    outb(0x40, (uint8_t)(PIT_DIVISOR >> 8));
}

void pit_on_irq(void) { ++ticks; }
uint32_t pit_ticks(void) { return ticks; }

uint32_t pit_frequency_millihz(void)
{
    return PIT_INPUT_HZ * 1000u / PIT_DIVISOR;
}

static void print_decimal(uint32_t value)
{
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (count) console_putc(digits[--count]);
}

static void ticks_command(const char* args)
{
    (void)args;
    console_write("Ticks: ");
    print_decimal(pit_ticks());
    console_write(" | PIT mHz: ");
    print_decimal(pit_frequency_millihz());
    console_putc('\n');
}

int pit_commands_init(void)
{
    static const struct shell_command command = {
        "ticks", "shows elapsed hardware ticks", ticks_command
    };
    return shell_register_command(&command);
}
