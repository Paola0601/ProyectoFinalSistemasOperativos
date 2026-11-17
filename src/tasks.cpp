#include "tasks.h"

extern "C" void task_context_switch(uint32_t** previous_stack, uint32_t* next_stack);

namespace tasks {
namespace {

TCB* running = nullptr;
uint32_t* kernel_stack = nullptr;

void return_to_kernel(TaskState state)
{
    TCB& task = *running;
    task.state = state;
    running = nullptr;
    task_context_switch(&task.saved_stack, kernel_stack);
}

[[noreturn]] void task_start()
{
    running->entry();
    return_to_kernel(TaskState::Finished);
    __builtin_trap();
}

}  // namespace

bool initialize(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry)
{
    if (task.state != TaskState::Uninitialized || entry == nullptr) return false;

    // El marco inicial imita los registros apilados por task_context_switch.
    // Al entrar a task_start, ESP queda a 4 bytes del límite alineado a 16.
    uint32_t* stack = task.stack + TCB::stack_words;
    *--stack = 0;  // Dirección de retorno de task_start, que nunca retorna.
    *--stack = reinterpret_cast<uint32_t>(&task_start);
    *--stack = 0;  // EBP
    *--stack = 0;  // EBX
    *--stack = 0;  // ESI
    *--stack = 0;  // EDI

    task.tid = tid;
    task.process = &process;
    task.entry = entry;
    task.saved_stack = stack;
    task.state = TaskState::Ready;
    return true;
}

bool resume(TCB& task)
{
    if (running != nullptr || task.state != TaskState::Ready) return false;

    task.state = TaskState::Running;
    running = &task;
    task_context_switch(&kernel_stack, task.saved_stack);
    return true;
}

bool yield()
{
    if (running == nullptr) return false;

    return_to_kernel(TaskState::Ready);
    return true;
}

}  // namespace tasks
