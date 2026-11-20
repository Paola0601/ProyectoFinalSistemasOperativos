#include "sync_experiment.h"
extern "C" {
#include "console.h"
#include "shell.h"
#include "string.h"
}
namespace {
void number(uint32_t n)
{
    char digits[10]; size_t size = 0;
    do { digits[size++] = '0' + n % 10; n /= 10; } while (n);
    while (size) console_putc(digits[--size]);
}
void racetest(const char* args)
{
    while (*args == ' ' || *args == '\t') args++;
    const bool protected_run = strcmp(args, "protected") == 0;
    if (*args && !protected_run) { console_line("Uso: racetest [protected]"); return; }
    experiments::CounterResult result;
    const bool passed = protected_run ? experiments::counter_protected(result)
                                      : experiments::counter_loss(result);
    if (!passed) {
        console_line(result.stacks_released
            ? "ERROR: no se pudo completar el experimento"
            : "ERROR: grupo pendiente o recursos no recuperados");
        return;
    }
    if (protected_run) {
        console_line("Contador protegido por un semaforo de un permiso");
    } else {
        console_line("Contador sin proteccion: 2 hilos, 10 incrementos por hilo");
        console_line("Intercalacion cooperativa controlada, sin mutex ni semaforo");
        console_line("Primera ronda: A lee 0, B lee 0, A escribe 1, B escribe 1");
    }
    console_write("Esperado sin perdida: "); number(result.expected); console_putc('\n');
    console_write("Obtenido: "); number(result.actual); console_putc('\n');
    console_write("Actualizaciones perdidas: "); number(result.expected - result.actual);
    console_putc('\n');
    if (protected_run) {
        console_write("Bloqueos observados: ");
        number(result.observations_of_blocking); console_putc('\n');
        console_line("PASS racetest protected: contador protegido");
    } else {
        console_line("PASS racetest: actualizacion perdida reproducida");
        console_line("Comparacion con proteccion: racetest protected");
    }
}
}
extern "C" int sync_experiment_commands_init(void)
{
    static const shell_command command = {
        "racetest", "compara un contador compartido con o sin semaforo", racetest
    };
    return shell_register_command(&command);
}
