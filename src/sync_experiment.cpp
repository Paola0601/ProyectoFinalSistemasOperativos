#include "sync_experiment.h"
#include "scheduler.h"
#include "semaphore.h"
extern "C" {
#include "irq.h"
}
namespace {
constexpr tasks::PCB process{7};
tasks::TCB workers[2];
volatile uint32_t counter = 0;
bool workers_ok = true;
constexpr uint32_t repetitions = 10;
synchronization::Semaphore* counter_gate = nullptr;
uint32_t blocking_observations = 0;

void increment()
{
    for (uint32_t i = 0; i < repetitions; ++i) {
        const uint32_t previous = counter;
        /* Ambos hilos leen antes de que cualquiera escriba. */
        if (!tasks::yield()) workers_ok = false;
        counter = previous + 1;
        /* Ambos completan esta ronda antes de empezar la siguiente. */
        if (!tasks::yield()) workers_ok = false;
    }
}
void increment_protected()
{
    const tasks::TCB& peer = tasks::current() == &workers[0] ? workers[1] : workers[0];
    for (uint32_t i = 0; i < repetitions; ++i) {
        if (!counter_gate->wait()) {
            workers_ok = false;
            return;
        }
        const uint32_t previous = counter;
        // La misma cesión entre leer y escribir deja al otro hilo intentar entrar.
        const bool yielded = tasks::yield();
        if (peer.state == tasks::TaskState::Blocked) ++blocking_observations;
        counter = previous + 1;
        if (!counter_gate->signal() || !yielded || !tasks::yield()) {
            workers_ok = false;
            return;
        }
    }
}

bool run_counter(experiments::CounterResult& result, tasks::TaskEntry entry,
                 synchronization::Semaphore* gate = nullptr)
{
    result = {2 * repetitions, 0, false, 0};
    if (!scheduler::reset()) return false;
    for (size_t i = 0; i < 2; ++i) {
        if (!tasks::initialize_dynamic(workers[i], i + 1, process, entry) ||
            !scheduler::add(workers[i])) {
            const bool released = workers[i].stack_frame == 0 ||
                                  tasks::release_stack(workers[i]);
            const bool canceled = scheduler::cancel_pending();
            result.stacks_released = released && canceled;
            return false;
        }
    }
    counter = 0;
    workers_ok = true;
    blocking_observations = 0;
    counter_gate = gate;
    bool completed;
    if (gate == nullptr) {
        // Conservar la intercalación y los turnos del experimento original.
        const uint32_t flags = irq_save();
        completed = scheduler::run(0);
        irq_restore(flags);
    } else {
        completed = scheduler::run(0);
    }
    counter_gate = nullptr;
    result.actual = counter;
    result.observations_of_blocking = blocking_observations;
    bool finished = completed && workers_ok;
    for (size_t i = 0; i < 2; ++i) {
        if (workers[i].state != tasks::TaskState::Finished ||
            workers[i].stack_frame != 0 || workers[i].scheduled) finished = false;
    }
    if (!finished) {
        result.stacks_released = scheduler::cancel_pending();
        return false;
    }
    result.stacks_released = true;
    return true;
}
}

namespace experiments {

bool counter_loss(CounterResult& result)
{
    return run_counter(result, increment) && result.actual == repetitions;
}

bool counter_protected(CounterResult& result)
{
    synchronization::Semaphore gate{1};
    return run_counter(result, increment_protected, &gate) &&
           result.actual == result.expected && result.observations_of_blocking != 0;
}
}
