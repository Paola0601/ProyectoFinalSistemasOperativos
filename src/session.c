#include "session.h"

struct minios_session session;

int session_valid(const struct minios_session* state)
{
    if (state->history_next >= COMMAND_HISTORY || state->history_count > COMMAND_HISTORY ||
        state->clock_12h > 1 || state->high_contrast > 1 || state->theme > 3) return 0;
    for (unsigned row = 0; row < COMMAND_HISTORY; row++) {
        unsigned i = 0;
        for (; i < SHELL_MAX_LINE && state->history[row][i]; i++) {
            unsigned char c = state->history[row][i];
            if ((c < 32 && c != '\t') || c > 126) return 0;
        }
        if (i == SHELL_MAX_LINE) return 0;
    }
    return 1;
}
