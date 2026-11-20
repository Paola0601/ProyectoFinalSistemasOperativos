#include "sync_experiment.h"
#include "scheduler.h"
extern "C" {
#include "irq.h"
}
namespace {
constexpr tasks::PCB process{7};
tasks::TCB workers[2];
volatile uint32_t counter = 0;
bool workers_ok = true;
constexpr uint32_t repetitions = 10;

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
}
namespace experiments {
bool counter_loss(CounterResult& result)
{
    result = {2 * repetitions, 0, false};
    if (!scheduler::reset()) return false;
    for (size_t i = 0; i < 2; ++i) {
        if (!tasks::initialize_dynamic(workers[i], i + 1, process, increment) ||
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
    /* Un solo CPU: sin IRQ durante las 40 cesiones, la intercalacion es
     * reproducible. No es una prueba de preempcion ni un mutex. */
    const uint32_t flags = irq_save();
    const bool completed = scheduler::run(0);
    result.actual = counter;
    irq_restore(flags);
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
    return result.actual == repetitions && result.actual < result.expected;
}
}
