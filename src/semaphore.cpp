#include "semaphore.h"

extern "C" {
#include "irq.h"
}

namespace synchronization {

bool Semaphore::wait()
{
    const tasks::TCB* current = tasks::current();
    if (current == nullptr || !current->scheduled) return false;

    const uint32_t flags = irq_save();
    // Consultar los permisos y encolar el hilo forman una operación indivisible.
    bool acquired = true;
    if (permits_ != 0) --permits_;
    else acquired = scheduler::block_current(&waiters_);
    irq_restore(flags);
    return acquired;
}

bool Semaphore::signal()
{
    const uint32_t flags = irq_save();
    bool released = true;
    if (!waiters_.empty()) {
        // El permiso pertenece al hilo despertado desde antes de su próximo turno.
        released = scheduler::wake_one(waiters_);
    } else if (permits_ == ~uint32_t{0}) {
        released = false;
    } else {
        ++permits_;
    }
    irq_restore(flags);
    return released;
}

}  // namespace synchronization
