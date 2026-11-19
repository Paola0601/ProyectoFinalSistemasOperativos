#include "scheduler.h"

extern "C" {
#include "irq.h"
#include "pit.h"
#include "serial.h"
}

namespace {

constexpr tasks::PCB process{6};
tasks::TCB threads[2];
tasks::TCB outsider;
bool threads_ok = true;
uint32_t resumed = 0;
uint32_t stage = 0;

#define CHECK(expression) do { if (!(expression)) return false; } while (0)

void blocking_worker(size_t index)
{
    volatile uint32_t counter = 300 + index;
    if (scheduler::wake(threads[index]) || scheduler::sleep_ticks(1) ||
        scheduler::sleep_ticks(0x80000000u)) threads_ok = false;
    if (!scheduler::sleep_ticks(0)) threads_ok = false;
    if (!scheduler::block_current() || counter != 300 + index ||
        tasks::current() != &threads[index]) threads_ok = false;
    const uint32_t flags = irq_save();
    if (flags & 0x200u) threads_ok = false;
    irq_restore(flags);
    ++counter;
    if (counter != 301 + index) threads_ok = false;
    resumed |= 1u << index;
}

void worker_a() { blocking_worker(0); }
void worker_b() { blocking_worker(1); }

bool prepare(tasks::TaskEntry first, tasks::TaskEntry second = nullptr)
{
    CHECK(scheduler::reset());
    CHECK(tasks::initialize_dynamic(threads[0], 60, process, first));
    CHECK(scheduler::add(threads[0]));
    if (second != nullptr) {
        CHECK(tasks::initialize_dynamic(threads[1], 61, process, second));
        CHECK(scheduler::add(threads[1]));
    }
    return true;
}

bool check_blocked_group()
{
    CHECK(!tasks::block() && !scheduler::block_current() && !scheduler::sleep_ticks(0));
    CHECK(!scheduler::wake(outsider));
    CHECK(prepare(worker_a, worker_b));
    const uint32_t first_frame = threads[0].stack_frame;
    const uint32_t second_frame = threads[1].stack_frame;
    CHECK(first_frame != 0 && second_frame != 0 && first_frame != second_frame);
    CHECK(!scheduler::wake(threads[0]));  // Ready no se debe duplicar en la cola.
    CHECK(!scheduler::run(0));           // Todos bloqueados, pero ninguno ha terminado.
    CHECK(threads_ok && resumed == 0 && tasks::current() == nullptr);
    CHECK(!scheduler::reset() && !tasks::resume(threads[0]));
    CHECK(!tasks::release_stack(threads[0]));
    CHECK(!tasks::initialize_dynamic(threads[0], 62, process, worker_a));
    for (tasks::TCB& task : threads)
        CHECK(task.state == tasks::TaskState::Blocked && task.scheduled);
    CHECK(threads[0].stack_frame == first_frame && threads[1].stack_frame == second_frame);

    CHECK(scheduler::wake(threads[1]) && !scheduler::wake(threads[1]));
    CHECK(!scheduler::run(0));
    CHECK(threads_ok && resumed == 2);
    CHECK(threads[0].state == tasks::TaskState::Blocked && threads[0].stack_frame == first_frame);
    CHECK(threads[1].state == tasks::TaskState::Finished && threads[1].stack_frame == 0);
    CHECK(!scheduler::wake(threads[1]));
    CHECK(scheduler::wake(threads[0]) && scheduler::run(0));
    CHECK(threads_ok && resumed == 3);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(threads[i].state == tasks::TaskState::Finished && threads[i].stack_frame == 0);
        CHECK(!threads[i].scheduled && scheduler::task_at(i)->dispatches == 3);
    }
    CHECK(scheduler::reset());
    return true;
}

bool check_cancellation()
{
    resumed = 0;
    CHECK(prepare(worker_a, worker_b));
    CHECK(!scheduler::run(0) && threads_ok);
    CHECK(scheduler::cancel_pending() && scheduler::task_count() == 0);
    for (tasks::TCB& task : threads)
        CHECK(task.state == tasks::TaskState::Finished && task.stack_frame == 0 && !task.scheduled);
    return true;
}

void sleeping_worker()
{
    volatile uint32_t counter = 456;
    const uint32_t start = pit_ticks();
    if (scheduler::sleep_ticks(0xFFFFFFFFu) || !scheduler::sleep_ticks(2) ||
        pit_ticks() - start < 2 || counter != 456) threads_ok = false;
    const uint32_t flags = irq_save();
    if ((flags & 0x200u) == 0 || scheduler::sleep_ticks(1)) threads_ok = false;
    irq_restore(flags);
    // Reposos cortos repetidos ejercitan el despertar junto al retorno al kernel.
    for (size_t i = 0; i < 32; ++i) {
        const uint32_t tick = pit_ticks();
        if (!scheduler::sleep_ticks(1) || pit_ticks() - tick < 1) threads_ok = false;
    }
}

void early_sleeper()
{
    stage = 1;
    if (!scheduler::sleep_ticks(20)) threads_ok = false;
    stage = 2;
    if (!scheduler::block_current()) threads_ok = false;
    stage = 3;
}

void early_notifier()
{
    if (stage != 1 || !scheduler::wake(threads[0]) || scheduler::wake(threads[0]))
        threads_ok = false;
    if (!tasks::yield()) threads_ok = false;
    if (stage != 2 || !scheduler::sleep_ticks(25)) threads_ok = false;
    // El plazo anterior no debe despertar un bloqueo nuevo del mismo hilo.
    if (stage != 2 || threads[0].state != tasks::TaskState::Blocked ||
        !scheduler::wake(threads[0])) threads_ok = false;
}

bool check_timer()
{
    CHECK(prepare(sleeping_worker));
    CHECK(scheduler::run(1) && threads_ok);  // Sin hilos listos: esperar IRQ0 en el kernel.
    CHECK(threads[0].state == tasks::TaskState::Finished && threads[0].stack_frame == 0);
    CHECK(prepare(early_sleeper, early_notifier));
    CHECK(scheduler::run(0) && threads_ok && stage == 3);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(threads[i].state == tasks::TaskState::Finished && threads[i].stack_frame == 0);
        CHECK(!scheduler::task_at(i)->timed_wait);
    }
    CHECK(scheduler::reset());
    return true;
}

}  // namespace

extern "C" void blocking_selftest(void)
{
    const bool passed = check_blocked_group() && check_cancellation();
    serial_write(passed ? "PASS bloqueo: estados, contexto y pilas\n"
                        : "FAIL bloqueo: estados, contexto y pilas\n");
}

extern "C" void blocking_timer_selftest(void)
{
    const bool passed = check_timer();
    serial_write(passed ? "PASS bloqueo: reposo y despertar por IRQ0\n"
                        : "FAIL bloqueo: reposo y despertar por IRQ0\n");
}
