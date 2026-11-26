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
    bool ordered;
    bool ok = true;
    explicit Scenario(bool same_order) : ordered(same_order) {}
};
Scenario* scenario = nullptr;

void worker(size_t index)
{
    Scenario& s = *scenario;
    synchronization::Mutex* resources[] = {&s.first, &s.second};
    const size_t first = s.ordered ? 0 : index;
    const size_t second = 1 - first;
    if (!resources[first]->lock()) { s.ok = false; return; }
    if (!tasks::yield()) { s.ok = false; return; }
    if (!resources[second]->lock()) { s.ok = false; return; }
    if (!resources[second]->unlock()) s.ok = false;
    if (!resources[first]->unlock()) s.ok = false;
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
    Scenario local(ordered);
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
    bool released = true;
    if (!completed) released = scheduler::cancel_pending();
    for (size_t i = 0; i < 2; ++i) {
        if (workers[i].stack_frame || workers[i].scheduled ||
            workers[i].state != tasks::TaskState::Finished) released = false;
    }
    deadlock::Cycle after{};
    if (local.first.owner() || local.second.owner() || deadlock::find_cycle(after))
        released = false;
    // Mantener mutexes vivos hasta limpiar colas y propietarios.
    scenario = nullptr;
    irq_restore(flags);
    result.resources_released = released;
    return local.ok && expected && released;
}
}
