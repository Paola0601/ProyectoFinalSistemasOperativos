#ifndef MINIOS_DEADLOCK_DEMO_H
#define MINIOS_DEADLOCK_DEMO_H
#include "types.h"
enum demo_event {
    DEMO_ACQUIRED, DEMO_WAITING, DEMO_UNLOCKED, DEMO_CYCLE, DEMO_FINISHED, DEMO_CLEANUP
};

struct demo_snapshot {
    enum demo_event event;
    uint32_t owners[2];
    uint32_t waiters[2];
    uint32_t finished;
};

#ifdef __cplusplus
#include "deadlock.h"
namespace experiments {
struct DeadlockResult {
    deadlock::Cycle cycle;
    bool blocked[2];
    uint32_t finished;
    bool resources_released;
    // Dos hilos, hasta dos adquisiciones y dos desbloqueos por hilo.
    static constexpr unsigned trace_capacity = 16;
    demo_snapshot trace[trace_capacity];
    unsigned trace_count;
};
/* Demo sobre el detector de Leon, desde el kernel.
 * No cancela grupos ajenos pendientes. Los nombres son literales estaticos. */
bool deadlock_demo(bool ordered, DeadlockResult& result);
}
extern "C" {
#endif
void deadlock_panel_run(int ordered);
int deadlock_panel_current(struct demo_snapshot* snapshot, unsigned* step, unsigned* total);
void deadlock_panel_next(void);
int deadlock_demo_commands_init(void);
#ifdef __cplusplus
}
#endif
#endif
