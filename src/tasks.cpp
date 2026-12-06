#include "tasks.h"

extern "C" {
#include "irq.h"
#include "frames.h"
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

bool prepare_context(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry,
                     uint32_t* bottom)
{
    if ((task.state != TaskState::Uninitialized && task.state != TaskState::Finished) ||
        entry == nullptr || task.scheduled || task.stack_frame != 0) return false;

    // El marco inicial imita los registros apilados por task_context_switch.
    // Al entrar a task_start, ESP queda a 4 bytes del límite alineado a 16.
    uint32_t* stack = bottom + TCB::stack_words;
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

bool suspend(TaskState state, bool scheduled_only = true)
{
    const uint32_t flags = irq_save();
    if (running == nullptr || (state == TaskState::Blocked && scheduled_only && !running->scheduled)) {
        irq_restore(flags);
        return false;
    }
    return_to_kernel(state);
    irq_restore(flags);
    return true;
}

}  // namespace

bool initialize(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry)
{
    return prepare_context(task, tid, process, entry, task.stack);
}

bool initialize_dynamic(TCB& task, uint32_t tid, const PCB& process, TaskEntry entry)
{
    static_assert(FRAME_SIZE == sizeof(task.stack), "La pila ocupa un frame completo");
    const uint32_t frame = frames_alloc();
    if (frame == 0) return false;
    if (!prepare_context(task, tid, process, entry, reinterpret_cast<uint32_t*>(frame))) {
        (void)frames_free(frame);
        return false;
    }
    task.stack_frame = frame;
    return true;
}

bool release_stack(TCB& task)
{
    if (task.scheduled || &task == running ||
        (task.state != TaskState::Ready && task.state != TaskState::Finished)) return false;
    if (task.stack_frame == 0) return true;
    if (!frames_free(task.stack_frame)) return false;
    task.stack_frame = 0;
    task.saved_stack = nullptr;
    if (task.state == TaskState::Ready) task.state = TaskState::Uninitialized;
    return true;
}

const uint32_t* stack_begin(const TCB& task)
{
    return task.stack_frame != 0 ? reinterpret_cast<const uint32_t*>(task.stack_frame) : task.stack;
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
    return suspend(TaskState::Ready);
}

bool block() { return suspend(TaskState::Blocked); }

bool block_native() { return suspend(TaskState::Blocked, false); }

bool wake_native(TCB& task)
{
    if (task.scheduled || task.state != TaskState::Blocked) return false;
    task.state = TaskState::Ready;
    return true;
}

TCB* current() { return running; }

}  // namespace tasks
