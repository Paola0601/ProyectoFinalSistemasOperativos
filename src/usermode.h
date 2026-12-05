#ifndef MINIOS_USERMODE_H
#define MINIOS_USERMODE_H
#include "exceptions.h"
void usermode_init(void);
void usermode_timer(void);
int usermode_dispatch(struct interrupt_frame* frame);
void usermode_command(const char* args);
#endif
