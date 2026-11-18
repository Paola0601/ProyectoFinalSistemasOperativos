#include "tasks.h"

extern "C" {
#include "irq.h"
}

extern "C" void task_context_switch(uint32_t** previous_stack, uint32_t* next_stack);

namespace tasks {
namespace {

TCB* running = nullptr;
uint32_t* kernel_stack = nullptr;

void return_to_kernel(TaskState state)
{
    // El llamador ya deshabilitó IRQ. El contexto del kernel las restaurará.
    TCB& task = *running;
    task.state = state;
    running = nullptr;
    task_context_switch(&task.saved_stack, kernel_stack);
}

[[noreturn]] void task_start()
{
    irq_restore(running->launch_flags);
    running->entry();
    (void)irq_save();
    return_to_kernel(TaskState::Finished);
    __builtin_trap();
}

}  // namespace

bool initialize(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry)
{
    if ((task.state != TaskState::Uninitialized && task.state != TaskState::Finished) ||
        entry == nullptr) return false;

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
    const uint32_t flags = irq_save();
    if (running != nullptr || task.state != TaskState::Ready) {
        irq_restore(flags);
        return false;
    }

    task.launch_flags = flags;
    task.state = TaskState::Running;
    running = &task;
    task_context_switch(&kernel_stack, task.saved_stack);
    irq_restore(flags);
    return true;
}

bool yield()
{
    const uint32_t flags = irq_save();
    if (running == nullptr) {
        irq_restore(flags);
        return false;
    }

    return_to_kernel(TaskState::Ready);
    irq_restore(flags);
    return true;
}

TCB* current() { return running; }

}  // namespace tasks
