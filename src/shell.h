#ifndef MINIOS_SHELL_H
#define MINIOS_SHELL_H

#include "types.h"

#define SHELL_MAX_COMMANDS 64
#define SHELL_MAX_LINE 128
typedef void (*shell_command_handler)(const char* args);
struct shell_command {
    const char* name;
    const char* help;
    shell_command_handler handler;
};
enum shell_register_result {
    SHELL_REGISTER_OK = 0,
    SHELL_REGISTER_INVALID = -1,
    SHELL_REGISTER_DUPLICATE = -2,
    SHELL_REGISTER_FULL = -3
};

/* Registra antes de shell_run; esta agrega los comandos base.
 * Copia el descriptor, pero name/help deben vivir durante toda la ejecucion.
 * No invocar desde IRQ ni modificar el registro durante su recorrido. */
int shell_register_command(const struct shell_command* command);
size_t shell_command_count(void);
const struct shell_command* shell_command_at(size_t index);
/* Ejecuta una linea de la terminal del escritorio con comandos breves. */
void shell_window_execute(char* line, uint32_t* pinky_pid, int* live);
const char* shell_history_recall(size_t* offset, char* draft, const char* current,
                                size_t length, int older);
void shell_run(uint32_t mbi, int start_desktop);

#endif
