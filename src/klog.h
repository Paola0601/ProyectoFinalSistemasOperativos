#ifndef MINIOS_KLOG_H
#define MINIOS_KLOG_H

void klog_event(const char* component, const char* message);
void klog_command(const char* args);

#endif
