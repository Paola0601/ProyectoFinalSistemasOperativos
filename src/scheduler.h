#ifndef MINIOS_SCHEDULER_H
#define MINIOS_SCHEDULER_H

#include "types.h"

#ifdef __cplusplus
#include "ready_queue.h"

namespace scheduler {

struct TaskInfo {
    tasks::TCB* task;
    uint32_t dispatches;
    uint32_t cpu_ticks;
    uint32_t preemptions;
};

// Las tareas registradas deben seguir existiendo hasta el siguiente reset.
bool reset();
// Cancela el grupo pendiente desde el kernel y devuelve sus pilas dinámicas.
bool cancel_pending();
bool add(tasks::TCB& task);
size_t task_count();
const TaskInfo* task_at(size_t index);

// Ejecuta hasta terminar las tareas. Quantum 0 habilita cesión cooperativa.
// Para quantum mayor que 0, el PIT debe estar activo y las IRQ habilitadas.
bool run(uint32_t quantum_ticks = 3);

}  // namespace scheduler

extern "C" {
#endif

/* IRQ0 llama después del EOI al PIC. Ignora ticks fuera de un hilo. */
void scheduler_on_timer(void);
int scheduler_commands_init(void);

#ifdef __cplusplus
}
#endif

#endif
