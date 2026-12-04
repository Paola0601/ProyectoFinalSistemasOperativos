#ifndef MINIOS_POWER_H
#define MINIOS_POWER_H
/* Solo retorna si la accion no pudo completarse. */
const char* power_apply(int reboot, int save);
void power_shutdown(const char* args);
void power_reboot(const char* args);
#endif
