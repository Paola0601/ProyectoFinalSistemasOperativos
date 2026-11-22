#ifndef MINIOS_DEADLOCK_H
#define MINIOS_DEADLOCK_H

#include "scheduler.h"

namespace deadlock {

struct Step {
    uint32_t waiter_tid;
    uint32_t owner_tid;
    const char* resource_name;
};

struct Cycle {
    size_t length;
    Step steps[scheduler::ReadyQueue::capacity];
};

// Copia un ciclo en orden de espera. El último dueño es el primer hilo de la lista.
// Devuelve false y deja length en cero cuando no detecta un ciclo de mutexes.
// Los nombres pertenecen al llamador y deben seguir vivos al mostrar el resultado.
bool find_cycle(Cycle& cycle);

}  // namespace deadlock

#endif
