#ifndef MINIOS_SESSION_H
#define MINIOS_SESSION_H
#include "shell.h"
#define COMMAND_HISTORY 16u
struct minios_session {
    uint32_t history_next, history_count, clock_12h, high_contrast;
    char history[COMMAND_HISTORY][SHELL_MAX_LINE];
};
extern struct minios_session session;
int session_valid(const struct minios_session* state);
#endif
