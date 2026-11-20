#ifndef MINIOS_SYNC_EXPERIMENT_H
#define MINIOS_SYNC_EXPERIMENT_H
#include "types.h"
#ifdef __cplusplus
namespace experiments {
struct CounterResult {
    uint32_t expected;
    uint32_t actual;
    bool stacks_released;
    uint32_t observations_of_blocking;
};
/* Desde el kernel, fuera de IRQ/hilos. Reemplaza el ultimo grupo del scheduler.
 * Intercalacion cooperativa controlada; NO implementa sincronizacion. */
bool counter_loss(CounterResult& result);
bool counter_protected(CounterResult& result);
}
extern "C" {
#endif
int sync_experiment_commands_init(void);
#ifdef __cplusplus
}
#endif
#endif
