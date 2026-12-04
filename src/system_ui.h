#ifndef MINIOS_SYSTEM_UI_H
#define MINIOS_SYSTEM_UI_H
#include "framebuffer.h"

enum settings_view { SETTINGS_HOME, SETTINGS_DEVICES, SETTINGS_SHUTDOWN, SETTINGS_REBOOT };
struct settings_panel {
    enum settings_view view;
    const char* notice;
};

void system_clock(char output[12]);
void system_clock_command(const char* args);
void system_config_command(const char* args);
void system_devices_command(const char* args);
void settings_draw(const struct settings_panel* panel, struct surface target);
void settings_click(struct settings_panel* panel, int x, int y);
#endif
