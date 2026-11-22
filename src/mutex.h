#ifndef MINIOS_MUTEX_H
#define MINIOS_MUTEX_H

#include "scheduler.h"

namespace synchronization {

// El mutex y su nombre deben vivir durante todo el grupo que lo usa.
class Mutex {
public:
    explicit constexpr Mutex(const char* name) : name_(name) {}
    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

    // Desde un hilo registrado. Un segundo lock del mismo dueño devuelve false.
    bool lock();
    // Solo el dueño puede entregar el mutex al primer hilo en espera.
    bool unlock();

    const char* name() const { return name_; }
    // Consultar con IRQ deshabilitadas para combinar con otros datos del scheduler.
    const tasks::TCB* owner() const { return owner_; }

private:
    friend bool scheduler::run(uint32_t quantum_ticks);
    friend bool scheduler::cancel_pending();

    // El planificador llama a estas funciones con las IRQ deshabilitadas.
    static bool release_owned_by(tasks::TCB& task);
    static void discard_owned_by(tasks::TCB& task);

    void assign_owner(tasks::TCB& task);
    void clear_owner();
    bool release();

    const char* const name_;
    scheduler::WaitQueue waiters_;
    tasks::TCB* owner_ = nullptr;
    Mutex* next_owned_ = nullptr;
};

}  // namespace synchronization

#endif
