#ifndef MINIOS_SEMAPHORE_H
#define MINIOS_SEMAPHORE_H

#include "scheduler.h"

namespace synchronization {

class Semaphore {
public:
    explicit constexpr Semaphore(uint32_t initial) : permits_(initial) {}
    Semaphore(const Semaphore&) = delete;
    Semaphore& operator=(const Semaphore&) = delete;

    // Desde un hilo registrado. Consume un permiso o duerme hasta recibirlo.
    bool wait();
    // Desde el kernel o un hilo. Entrega un permiso al primero en espera o lo guarda.
    // Devuelve false si el contador ya alcanzó el máximo de uint32_t.
    bool signal();

private:
    uint32_t permits_;
    scheduler::WaitQueue waiters_;
};

}  // namespace synchronization

#endif
