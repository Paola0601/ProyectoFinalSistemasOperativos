#include "deadlock_demo.h"
extern "C" {
#include "console.h"
#include "shell.h"
#include "string.h"
}
namespace {
void number(uint32_t value)
{
    char text[10]; size_t length = 0;
    do { text[length++] = '0' + value % 10; value /= 10; } while (value);
    while (length) console_putc(text[--length]);
}
void demo(const char* args)
{
    while (*args == ' ' || *args == '\t') ++args;
    size_t size = strlen(args);
    while (size && (args[size-1] == ' ' || args[size-1] == '\t')) --size;
    bool ordered = size == 4 && memcmp(args, "safe", 4) == 0;
    if (size && !ordered) { console_line("Uso: deadlocktest [safe]"); return; }
    experiments::DeadlockResult result;
    if (!experiments::deadlock_demo(ordered, result)) {
        console_line("ERROR: grupo pendiente o fallo al ejecutar/limpiar la demo");
        return;
    }
    console_line("Demo cooperativa: 2 hilos y 2 mutexes de Leon");
    if (ordered) {
        console_line("Ambos solicitan R1 antes de R2");
        console_line("Detector: sin ciclo");
        console_write("Hilos terminados: "); number(result.finished); console_putc('\n');
        console_line("PASS deadlocktest safe: sin espera circular");
    } else {
        console_write("Detector: ciclo de "); number(result.cycle.length); console_line(" hilos");
        for (size_t i = 0; i < result.cycle.length; ++i) {
            const deadlock::Step& step = result.cycle.steps[i];
            console_write("TID "); number(step.waiter_tid); console_write(" espera ");
            console_write(step.resource_name); console_write(" de TID ");
            number(step.owner_tid); console_putc('\n');
        }
        console_line("PASS deadlocktest: ciclo detectado");
        console_line("Grupo de demo cancelado desde el kernel");
    }
    console_line("Pilas y propietarios liberados; sin ciclos tras limpiar");
}
}
extern "C" int deadlock_demo_commands_init(void)
{
    static const shell_command command = {
        "deadlocktest", "muestra un ciclo real de mutexes; safe evita el ciclo", demo
    };
    return shell_register_command(&command);
}
