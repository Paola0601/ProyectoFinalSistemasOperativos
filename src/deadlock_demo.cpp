#include "deadlock_demo.h"
#include "mutex.h"
extern "C" {
#include "irq.h"
}
namespace {
constexpr tasks::PCB process{9};
tasks::TCB workers[2];
struct Scenario {
    synchronization::Mutex first{"R1"};
    synchronization::Mutex second{"R2"};
    experiments::DeadlockResult& result;
    bool ordered;
    bool ok = true;
    Scenario(bool same_order, experiments::DeadlockResult& output)
        : result(output), ordered(same_order) {}

    void capture(demo_event event)
    {
        demo_snapshot snapshot{};
        snapshot.event = event;
        synchronization::Mutex* resources[] = {&first, &second};
        for (size_t i = 0; i < 2; ++i) {
            const tasks::TCB* owner = resources[i]->owner();
            if (owner) snapshot.owners[i] = owner->tid;
        }
        for (size_t i = 0; i < scheduler::task_count(); ++i) {
            const auto& info = *scheduler::task_at(i);
            if (info.task->state != tasks::TaskState::Blocked || !info.wait_queue) continue;
            for (size_t resource = 0; resource < 2; ++resource) {
                if (info.wait_queue->mutex() == resources[resource])
                    snapshot.waiters[resource] = info.task->tid;
            }
        }
        if (event == DEMO_WAITING && !snapshot.waiters[0] && !snapshot.waiters[1]) return;
        snapshot.finished = result.finished;
        if (result.trace_count < result.trace_capacity)
            result.trace[result.trace_count++] = snapshot;
    }
};
Scenario* scenario = nullptr;

void worker(size_t index)
{
    Scenario& s = *scenario;
    synchronization::Mutex* resources[] = {&s.first, &s.second};
    const size_t first = s.ordered ? 0 : index;
    const size_t second = 1 - first;
    if (!resources[first]->lock()) { s.ok = false; return; }
    s.capture(DEMO_ACQUIRED);
    if (!tasks::yield()) { s.ok = false; return; }
    s.capture(DEMO_WAITING);
    if (!resources[second]->lock()) { s.ok = false; return; }
    s.capture(DEMO_ACQUIRED);
    if (resources[second]->unlock()) s.capture(DEMO_UNLOCKED);
    else s.ok = false;
    if (resources[first]->unlock()) s.capture(DEMO_UNLOCKED);
    else s.ok = false;
}
void worker_a() { worker(0); }
void worker_b() { worker(1); }
}
namespace experiments {
bool deadlock_demo(bool ordered, DeadlockResult& result)
{
    result = {};
    if (!scheduler::reset()) return false;
    const tasks::TaskEntry entries[] = {worker_a, worker_b};
    for (size_t i = 0; i < 2; ++i) {
        if (!tasks::initialize_dynamic(workers[i], i + 1, process, entries[i]) ||
            !scheduler::add(workers[i])) {
            const bool released = workers[i].stack_frame == 0 ||
                                  tasks::release_stack(workers[i]);
            const bool canceled = scheduler::cancel_pending();
            result.resources_released = released && canceled;
            return false;
        }
    }
    Scenario local(ordered, result);
    scenario = &local;
    // Intercalacion cooperativa controlada en un CPU, sin esperar ticks.
    const uint32_t flags = irq_save();
    const bool completed = scheduler::run(0);
    for (size_t i = 0; i < 2; ++i) {
        result.blocked[i] = workers[i].state == tasks::TaskState::Blocked;
        if (workers[i].state == tasks::TaskState::Finished) ++result.finished;
    }
    // Consultar ANTES de cancelar, con los mutexes y sus duenos vivos.
    const bool found = deadlock::find_cycle(result.cycle);
    bool expected = ordered
        ? completed && result.finished == 2 && !found
        : !completed && result.blocked[0] && result.blocked[1] &&
          found && result.cycle.length == 2;
    if (!ordered && expected) {
        synchronization::Mutex* resources[] = {&local.first, &local.second};
        for (size_t i = 0; i < result.cycle.length; ++i) {
            const deadlock::Step& step = result.cycle.steps[i];
            if (step.waiter_tid < 1 || step.waiter_tid > 2 ||
                step.owner_tid != 3 - step.waiter_tid ||
                step.resource_name != resources[step.owner_tid - 1]->name())
                expected = false;
        }
    }
    if (expected) local.capture(ordered ? DEMO_FINISHED : DEMO_CYCLE);
    bool released = true;
    if (!completed) released = scheduler::cancel_pending();
    for (size_t i = 0; i < 2; ++i) {
        if (workers[i].stack_frame || workers[i].scheduled ||
            workers[i].state != tasks::TaskState::Finished) released = false;
    }
    deadlock::Cycle after{};
    if (local.first.owner() || local.second.owner() || deadlock::find_cycle(after))
        released = false;
    if (released && !completed) local.capture(DEMO_CLEANUP);
    // Mantener mutexes vivos hasta limpiar colas y propietarios.
    scenario = nullptr;
    irq_restore(flags);
    result.resources_released = released;
    return local.ok && expected && released;
}
}
