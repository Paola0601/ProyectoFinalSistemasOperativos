#include "shell.h"
#include "string.h"

static struct shell_command commands[SHELL_MAX_COMMANDS];
static size_t count;

int shell_register_command(const struct shell_command* command)
{
    if (!command || !command->name || !command->help || !command->handler ||
        !command->name[0]) {
        return SHELL_REGISTER_INVALID;
    }
    for (size_t i = 0; command->name[i]; i++) {
        unsigned char c = (unsigned char)command->name[i];
        if (c <= ' ' || c >= 127) return SHELL_REGISTER_INVALID;
    }
    for (size_t i = 0; i < count; i++) {
        if (strcmp(commands[i].name, command->name) == 0)
            return SHELL_REGISTER_DUPLICATE;
    }
    if (count == SHELL_MAX_COMMANDS) return SHELL_REGISTER_FULL;
    commands[count++] = *command;
    return SHELL_REGISTER_OK;
}

size_t shell_command_count(void) { return count; }

const struct shell_command* shell_command_at(size_t index)
{
    return index < count ? &commands[index] : NULL;
}
