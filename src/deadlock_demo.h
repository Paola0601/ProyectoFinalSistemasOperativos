#ifndef MINIOS_DEADLOCK_DEMO_H
#define MINIOS_DEADLOCK_DEMO_H
#include "types.h"
#ifdef __cplusplus
#include "deadlock.h"
namespace experiments {
struct DeadlockResult {
    deadlock::Cycle cycle;
    bool blocked[2];
    uint32_t finished;
    bool resources_released;
};
/* Demo sobre el detector de Leon, desde el kernel.
 * No cancela grupos ajenos pendientes. Los nombres son literales estaticos. */
bool deadlock_demo(bool ordered, DeadlockResult& result);
}
extern "C" {
#endif
struct demo_edge { uint32_t waiter, owner; const char* resource; };
void deadlock_panel_run(int ordered);
int deadlock_panel_latest(struct demo_edge* edge, unsigned index);
int deadlock_demo_commands_init(void);
#ifdef __cplusplus
}
#endif
#endif
