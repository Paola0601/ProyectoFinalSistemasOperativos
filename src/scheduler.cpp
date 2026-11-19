#include "scheduler.h"

extern "C" {
#include "irq.h"
#include "pit.h"
}

namespace scheduler {
namespace {

// También protege la cola cuando IRQ0 despierta un hilo.
struct IrqGuard {
    const uint32_t flags = irq_save();
    ~IrqGuard() { irq_restore(flags); }
};

ReadyQueue ready;
TaskInfo records[ReadyQueue::capacity]{};
size_t record_count = 0;
size_t pending_count = 0;
TaskInfo* active_record = nullptr;
bool active = false;
uint32_t quantum = 0;
uint32_t slice_ticks = 0;

TaskInfo* record_for(const tasks::TCB& task)
{
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task == &task) return &records[i];
    }
    return nullptr;
}

bool has_timed_waiters()
{
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task->state == tasks::TaskState::Blocked && records[i].timed_wait)
            return true;
    }
    return false;
}

}  // namespace

bool reset()
{
    IrqGuard guard;
    if (active || tasks::current() != nullptr || pending_count != 0 || ready.size() != 0)
        return false;
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task->scheduled) return false;
    }
    for (size_t i = 0; i < record_count; ++i) records[i] = {};
    record_count = 0;
    return true;
}

bool add(tasks::TCB& task)
{
    IrqGuard guard;
    if (active || tasks::current() != nullptr || task.scheduled ||
        record_count == ReadyQueue::capacity)
        return false;
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task == &task || records[i].task->tid == task.tid) return false;
    }
    if (!ready.push(task)) return false;
    task.scheduled = true;
    records[record_count++] = {&task, 0, 0, 0, false, 0};
    ++pending_count;
    return true;
}

bool cancel_pending()
{
    IrqGuard guard;
    if (active || tasks::current() != nullptr) return false;
    bool released = true;
    while (ready.size() != 0) (void)ready.pop();
    for (size_t i = 0; i < record_count; ++i) {
        tasks::TCB* task = records[i].task;
        records[i].timed_wait = false;
        task->scheduled = false;
        task->state = tasks::TaskState::Finished;
        if (!tasks::release_stack(*task)) released = false;
    }
    pending_count = 0;
    return released && reset();
}

size_t task_count() { return record_count; }

const TaskInfo* task_at(size_t index)
{
    return index < record_count ? &records[index] : nullptr;
}

bool block_current()
{
    IrqGuard guard;
    if (!active || tasks::current() == nullptr) return false;
    active_record->timed_wait = false;
    active_record->wake_tick = 0;
    return tasks::block();
}

bool wake(tasks::TCB& task)
{
    IrqGuard guard;
    if (!task.scheduled || task.state != tasks::TaskState::Blocked) return false;
    TaskInfo* info = record_for(task);
    if (info == nullptr) return false;
    task.state = tasks::TaskState::Ready;
    if (!ready.push(task)) {
        task.state = tasks::TaskState::Blocked;
        return false;
    }
    info->timed_wait = false;
    info->wake_tick = 0;
    return true;
}

bool sleep_ticks(uint32_t ticks)
{
    IrqGuard guard;
    if (!active || tasks::current() == nullptr || ticks > 0x7FFFFFFFu) return false;
    if (ticks == 0) return tasks::yield();
    if ((guard.flags & 0x200u) == 0) return false;
    active_record->wake_tick = pit_ticks() + ticks;
    active_record->timed_wait = true;
    return tasks::block();
}

bool run(uint32_t quantum_ticks)
{
    uint32_t entry_flags;
    {
        IrqGuard guard;
        if (active || tasks::current() != nullptr) return false;
        entry_flags = guard.flags;
        if (quantum_ticks != 0 && (entry_flags & 0x200u) == 0) return false;
        quantum = quantum_ticks;
        active = true;
    }

    bool success = true;
    for (;;) {
        tasks::TCB* task;
        {
            IrqGuard guard;
            task = ready.pop();
            if (task == nullptr) {
                active_record = nullptr;
                if (pending_count == 0) break;
                if (!has_timed_waiters() || (entry_flags & 0x200u) == 0) {
                    success = false;
                    break;
                }
                // IRQ0 puede llenar la cola. STI/HLT evita perder ese despertar.
                __asm__ volatile ("sti; hlt; cli" : : : "memory");
                continue;
            }
            active_record = record_for(*task);
            slice_ticks = 0;
            ++active_record->dispatches;
        }

        if (!tasks::resume(*task)) {
            success = false;
            break;
        }
        {
            IrqGuard guard;
            // IRQ0 pudo despertarlo al restaurar IF antes de llegar aquí.
            if (task->state == tasks::TaskState::Ready && !ready.contains(*task) &&
                !ready.push(*task)) {
                success = false;
                break;
            }
            if (task->state == tasks::TaskState::Finished) {
                task->scheduled = false;
                --pending_count;
                if (!tasks::release_stack(*task)) {
                    success = false;
                    break;
                }
            } else if (task->state != tasks::TaskState::Ready &&
                       task->state != tasks::TaskState::Blocked) {
                success = false;
                break;
            }
        }
    }
    {
        IrqGuard guard;
        active_record = nullptr;
        active = false;
    }
    return success;
}

void on_timer()
{
    const uint32_t now = pit_ticks();
    for (size_t i = 0; i < record_count; ++i) {
        TaskInfo& info = records[i];
        if (info.timed_wait && info.task->state == tasks::TaskState::Blocked &&
            now - info.wake_tick < 0x80000000u) (void)wake(*info.task);
    }

    if (!active || tasks::current() == nullptr) return;
    ++active_record->cpu_ticks;
    if (quantum == 0) return;
    if (++slice_ticks >= quantum) {
        ++active_record->preemptions;
        (void)tasks::yield();
    }
}

}  // namespace scheduler

extern "C" void scheduler_on_timer(void)
{
    scheduler::on_timer();
}
