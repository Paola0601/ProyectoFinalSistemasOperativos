#ifndef MINIOS_TASKS_H
#define MINIOS_TASKS_H

#include "types.h"

namespace tasks {

struct PCB {
    uint32_t pid;
};

enum class TaskState : uint8_t {
    Uninitialized,
    Ready,
    Running,
    Finished,
};

using TaskEntry = void (*)();

struct TCB {
    static constexpr size_t stack_words = 4096 / sizeof(uint32_t);

    TCB() = default;
    TCB(const TCB&) = delete;
    TCB& operator=(const TCB&) = delete;

    uint32_t tid = 0;
    const PCB* process = nullptr;
    TaskState state = TaskState::Uninitialized;
    TaskEntry entry = nullptr;
    uint32_t* saved_stack = nullptr;
    alignas(16) uint32_t stack[stack_words]{};
};

// El proceso y el TCB deben vivir hasta que el hilo termine.
bool initialize(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry);

// Llamar desde el kernel, fuera de un hilo y sin interrupciones de hardware.
// Devuelve el control cuando el hilo cede o termina.
bool resume(TCB& task);

// Cede la CPU al kernel. Devuelve true cuando el hilo se reanuda.
bool yield();

}  // namespace tasks

#endif
