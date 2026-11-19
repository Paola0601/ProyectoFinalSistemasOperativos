#include "scheduler.h"

extern "C" {
#include "irq.h"
}

namespace scheduler {
namespace {

ReadyQueue ready;
TaskInfo records[ReadyQueue::capacity]{};
size_t record_count = 0;
TaskInfo* active_record = nullptr;
bool active = false;
uint32_t quantum = 0;
uint32_t slice_ticks = 0;

}  // namespace

bool reset()
{
    if (active || tasks::current() != nullptr || ready.size() != 0) return false;
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task->scheduled) return false;
    }
    for (size_t i = 0; i < record_count; ++i) records[i] = {};
    record_count = 0;
    return true;
}

bool add(tasks::TCB& task)
{
    if (active || tasks::current() != nullptr || task.scheduled ||
        record_count == ReadyQueue::capacity)
        return false;
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].task == &task || records[i].task->tid == task.tid) return false;
    }
    if (!ready.push(task)) return false;
    task.scheduled = true;
    records[record_count++] = {&task, 0, 0, 0};
    return true;
}

bool cancel_pending()
{
    if (active || tasks::current() != nullptr) return false;
    bool released = true;
    while (ready.size() != 0) (void)ready.pop();
    for (size_t i = 0; i < record_count; ++i) {
        tasks::TCB* task = records[i].task;
        task->scheduled = false;
        task->state = tasks::TaskState::Finished;
        if (!tasks::release_stack(*task)) released = false;
    }
    return released && reset();
}

size_t task_count() { return record_count; }

const TaskInfo* task_at(size_t index)
{
    return index < record_count ? &records[index] : nullptr;
}

bool run(uint32_t quantum_ticks)
{
    if (active || tasks::current() != nullptr) return false;
    const uint32_t flags = irq_save();
    irq_restore(flags);
    if (quantum_ticks != 0 && (flags & 0x200u) == 0) return false;

    quantum = quantum_ticks;
    active = true;
    bool success = true;
    while (tasks::TCB* task = ready.pop()) {
        for (size_t i = 0; i < record_count; ++i) {
            if (records[i].task == task) active_record = &records[i];
        }
        slice_ticks = 0;
        ++active_record->dispatches;
        if (!tasks::resume(*task)) {
            success = false;
            break;
        }
        if (task->state == tasks::TaskState::Ready && !ready.push(*task)) {
            success = false;
            break;
        }
        if (task->state != tasks::TaskState::Ready &&
            task->state != tasks::TaskState::Finished) {
            success = false;
            break;
        }
        if (task->state == tasks::TaskState::Finished) {
            task->scheduled = false;
            if (!tasks::release_stack(*task)) {
                success = false;
                break;
            }
        }
    }
    active_record = nullptr;
    active = false;
    return success;
}

void on_timer()
{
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
