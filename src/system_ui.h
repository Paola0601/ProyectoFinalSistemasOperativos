#ifndef MINIOS_SYSTEM_UI_H
#define MINIOS_SYSTEM_UI_H
#include "framebuffer.h"

enum settings_view { SETTINGS_HOME, SETTINGS_THEMES, SETTINGS_DEVICES, SETTINGS_MEMORY, SETTINGS_DEADLOCK, SETTINGS_SHUTDOWN, SETTINGS_REBOOT };
struct settings_panel {
    enum settings_view view;
    const char* notice;
};

struct desktop_theme {
    const char* name;
    uint32_t horizon, footer, accent, control, focus;
};

const struct desktop_theme* system_theme(void);
void system_datetime(char time[12], char date[11]);
void system_clock_command(const char* args);
void system_config_command(const char* args);
void system_devices_command(const char* args);
void settings_draw(const struct settings_panel* panel, struct surface target);
void settings_click(struct settings_panel* panel, int x, int y);
#endif
