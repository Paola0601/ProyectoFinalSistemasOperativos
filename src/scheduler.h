#ifndef MINIOS_SCHEDULER_H
#define MINIOS_SCHEDULER_H

#include "types.h"

#ifdef __cplusplus
#include "ready_queue.h"

namespace scheduler {

class WaitQueue;

struct TaskInfo {
    tasks::TCB* task;
    uint32_t dispatches;
    uint32_t cpu_ticks;
    uint32_t preemptions;
    bool timed_wait;
    uint32_t wake_tick;
    WaitQueue* wait_queue = nullptr;
    TaskInfo* next_waiter = nullptr;
};

// Cola FIFO de hilos bloqueados sobre un recurso. Su vida debe cubrir la espera.
class WaitQueue {
public:
    constexpr WaitQueue() = default;
    WaitQueue(const WaitQueue&) = delete;
    WaitQueue& operator=(const WaitQueue&) = delete;

    // Consultar con IRQ deshabilitadas si se combina con otra operación.
    bool empty() const { return head_ == nullptr; }
    tasks::TCB* front() const { return head_ != nullptr ? head_->task : nullptr; }
    const synchronization::Mutex* mutex() const { return mutex_; }

private:
    friend class synchronization::Mutex;
    friend bool block_current(WaitQueue* queue);
    friend bool wake_one(WaitQueue& queue);
    friend bool cancel_pending();

    TaskInfo* head_ = nullptr;
    TaskInfo* tail_ = nullptr;
    const synchronization::Mutex* mutex_ = nullptr;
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
// Devuelve false si solo quedan bloqueadas sin plazo; pueden despertarse y reanudarse.
bool run(uint32_t quantum_ticks = 3);

// Si se indica una cola, el hilo solo se despierta a través de esa cola.
bool block_current(WaitQueue* queue = nullptr);
bool wake(tasks::TCB& task);
bool wake_one(WaitQueue& queue);

// Reposo por IRQ0. Acepta hasta 0x7FFFFFFF ticks; cero equivale a ceder el turno.
bool sleep_ticks(uint32_t ticks);

}  // namespace scheduler

extern "C" {
#endif

/* IRQ0 llama después del EOI: despierta plazos y contabiliza el hilo actual. */
void scheduler_on_timer(void);
int scheduler_commands_init(void);

#ifdef __cplusplus
}
#endif

#endif
