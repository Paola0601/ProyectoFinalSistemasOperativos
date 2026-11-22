#include "deadlock.h"
#include "mutex.h"
#include "semaphore.h"

extern "C" {
#include "serial.h"
}

namespace {

constexpr tasks::PCB process{9};
tasks::TCB threads[4];
synchronization::Mutex locks[] = {
    synchronization::Mutex{"R1"}, synchronization::Mutex{"R2"}, synchronization::Mutex{"R3"},
};
synchronization::Semaphore gate{0};
size_t cycle_size = 0;
bool workers_ok = true;
uint32_t finished_waiters = 0;

#define CHECK(expression) do { \
    if (!(expression)) { \
        serial_write("FAIL deadlock: " #expression "\n"); \
        return false; \
    } \
} while (0)

bool add_thread(size_t index, tasks::TaskEntry entry)
{
    tasks::TCB& task = threads[index];
    if (!tasks::initialize_dynamic(task, index + 1, process, entry)) return false;
    if (scheduler::add(task)) return true;
    (void)tasks::release_stack(task);
    return false;
}

bool stacks_released()
{
    for (const tasks::TCB& thread : threads) {
        if (thread.stack_frame != 0 || thread.scheduled) return false;
    }
    return true;
}

void cycle_worker()
{
    const size_t index = tasks::current()->tid - 1;
    if (locks[index].lock() && tasks::yield())
        (void)locks[(index + 1) % cycle_size].lock();
    // Los hilos del ciclo permanecen bloqueados hasta que se cancela el grupo.
    workers_ok = false;
}

void upstream_waiter()
{
    if (tasks::yield()) (void)locks[0].lock();
    workers_ok = false;
}

bool check_cycle(size_t size, bool with_upstream)
{
    cycle_size = size;
    if (with_upstream) CHECK(add_thread(3, upstream_waiter));
    for (size_t i = 0; i < size; ++i) CHECK(add_thread(i, cycle_worker));
    CHECK(!scheduler::run(0) && workers_ok);
    if (with_upstream) CHECK(threads[3].state == tasks::TaskState::Blocked);
    for (size_t i = 0; i < size; ++i) {
        CHECK(threads[i].state == tasks::TaskState::Blocked && locks[i].owner() == &threads[i]);
        CHECK(threads[i].stack_frame != 0);
        CHECK(!scheduler::wake(threads[i]));
    }

    deadlock::Cycle cycle{};
    CHECK(deadlock::find_cycle(cycle) && cycle.length == size);
    for (size_t i = 0; i < size; ++i) {
        const deadlock::Step& edge = cycle.steps[i];
        CHECK(edge.waiter_tid >= 1 && edge.waiter_tid <= size);
        CHECK(edge.owner_tid == (edge.waiter_tid % size) + 1);
        CHECK(edge.owner_tid == cycle.steps[(i + 1) % size].waiter_tid);
        CHECK(edge.resource_name == locks[edge.owner_tid - 1].name());
    }

    CHECK(scheduler::cancel_pending() && stacks_released());
    CHECK(!deadlock::find_cycle(cycle) && cycle.length == 0);
    for (size_t i = 0; i < size; ++i) CHECK(locks[i].owner() == nullptr);
    return true;
}

void holder()
{
    if (!locks[0].lock() || !locks[1].lock() || locks[0].lock() || !tasks::yield()) {
        workers_ok = false;
        return;
    }
    deadlock::Cycle cycle{};
    if (threads[1].state != tasks::TaskState::Blocked ||
        threads[2].state != tasks::TaskState::Blocked || deadlock::find_cycle(cycle) ||
        !locks[0].unlock() || locks[0].owner() != &threads[1]) workers_ok = false;
    // El planificador entrega R2 al terminar este hilo.
}

void contender()
{
    synchronization::Mutex& mutex = locks[tasks::current()->tid - 2];
    if (mutex.unlock() || !mutex.lock() || mutex.owner() != tasks::current() ||
        !mutex.unlock()) workers_ok = false;
    ++finished_waiters;
}

bool check_acyclic_waits()
{
    CHECK(add_thread(0, holder) && add_thread(1, contender) && add_thread(2, contender));
    CHECK(scheduler::run(0) && workers_ok && finished_waiters == 2);
    deadlock::Cycle cycle{};
    CHECK(!deadlock::find_cycle(cycle) && locks[0].owner() == nullptr && locks[1].owner() == nullptr);
    CHECK(stacks_released());
    return scheduler::reset();
}

void semaphore_waiter() { (void)gate.wait(); }

bool check_non_mutex_wait()
{
    CHECK(add_thread(0, semaphore_waiter));
    CHECK(!scheduler::run(0) && threads[0].state == tasks::TaskState::Blocked);
    deadlock::Cycle cycle{};
    CHECK(!deadlock::find_cycle(cycle) && cycle.length == 0);
    return scheduler::cancel_pending() && stacks_released();
}

}  // namespace

extern "C" void deadlock_selftest(void)
{
    const bool cycles = check_cycle(2, false) && check_cycle(3, true);
    serial_write(cycles ? "PASS deadlock: ciclos de dos y tres hilos\n"
                         : "FAIL deadlock: ciclos de dos y tres hilos\n");
    const bool lifetimes = cycles && check_acyclic_waits() && check_non_mutex_wait();
    serial_write(lifetimes ? "PASS deadlock: espera normal, entrega y memoria\n"
                            : "FAIL deadlock: espera normal, entrega y memoria\n");
    if (!lifetimes) (void)scheduler::cancel_pending();
}
