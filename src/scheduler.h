#ifndef MINIOS_SCHEDULER_H
#define MINIOS_SCHEDULER_H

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
bool add(tasks::TCB& task);
size_t task_count();
const TaskInfo* task_at(size_t index);

// Ejecuta hasta terminar las tareas. Quantum 0 habilita cesión cooperativa.
// Para quantum mayor que 0, el PIT debe estar activo y las IRQ habilitadas.
bool run(uint32_t quantum_ticks = 3);

// IRQ0 llama después de enviar EOI al PIC. Solo cambia de hilo si hay uno activo.
void on_timer();

}  // namespace scheduler

#endif
