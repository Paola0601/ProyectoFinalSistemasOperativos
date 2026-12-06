#ifndef MINIOS_TASKS_H
#define MINIOS_TASKS_H

#include "types.h"

namespace synchronization { class Mutex; }

namespace tasks {

enum class ProcessState : uint8_t { New, Ready, Running, Blocked, Exited, Killed };

struct PCB {
    uint32_t pid;
    uint32_t parent_pid = 0;
    const char* name = "kernel";
    ProcessState state = ProcessState::New;
    uint32_t thread_count = 0;
    uint32_t data_frame = 0;
    uint32_t messages = 0;
    int32_t exit_code = 0;
    uint32_t created_tick = 0;
    uint32_t finished_tick = 0;
    bool managed = false;
};

enum class TaskState : uint8_t {
    Uninitialized,
    Ready,
    Running,
    Finished,
    Blocked,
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
    uint32_t launch_flags = 0;
    uint32_t stack_frame = 0;
    bool scheduled = false;
    alignas(16) uint32_t stack[stack_words]{};

private:
    friend class synchronization::Mutex;
    synchronization::Mutex* owned_mutexes_ = nullptr;
};

// El proceso y el TCB deben vivir hasta que el hilo termine.
// Un TCB terminado se puede preparar de nuevo cuando ya salió del planificador.
bool initialize(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry);

// Pila de un frame de Romina. Requiere frames_init y mapeo identidad.
bool initialize_dynamic(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry);

// Libera una pila dinámica terminada o preparada que esté fuera del planificador.
bool release_stack(TCB& task);
const uint32_t* stack_begin(const TCB& task);

// Llamar desde el kernel, fuera de un hilo. Preserva IF en cada contexto.
// Devuelve el control cuando el hilo cede, se bloquea o termina.
bool resume(TCB& task);

// Cede la CPU al kernel. Devuelve true cuando el hilo se reanuda.
bool yield();

// Uso del planificador: suspende un hilo registrado hasta que lo despierten.
bool block();
bool block_native();
bool wake_native(TCB& task);

// Devuelve nullptr mientras el kernel está entre dos ejecuciones de hilos.
TCB* current();

}  // namespace tasks

#endif
