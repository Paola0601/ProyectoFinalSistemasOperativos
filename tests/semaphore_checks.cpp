#include "semaphore.h"

extern "C" {
#include "irq.h"
#include "serial.h"
}

namespace {

constexpr tasks::PCB process{8};
synchronization::Semaphore gate{0};
tasks::TCB threads[4];
uint32_t order[4];
size_t length = 0;
bool workers_ok = true;

#define CHECK(expression) do { if (!(expression)) return false; } while (0)

void take_permit()
{
    if (!gate.wait()) {
        workers_ok = false;
        return;
    }
    const uint32_t flags = irq_save();
    if ((flags & 0x200u) == 0 || length == 4) workers_ok = false;
    else order[length++] = tasks::current()->tid;
    irq_restore(flags);
}

bool add_thread(size_t index)
{
    return tasks::initialize(threads[index], index + 1, process, take_permit) &&
           scheduler::add(threads[index]);
}

bool check_fifo()
{
    CHECK(scheduler::reset());
    CHECK(add_thread(0) && add_thread(1) && add_thread(2));
    CHECK(!scheduler::run(0) && length == 0);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(threads[i].state == tasks::TaskState::Blocked);
        CHECK(!scheduler::wake(threads[i]));
    }

    // El recién llegado se despacha antes que los despertados. No puede tomar
    // ninguno de los dos permisos que ya fueron entregados.
    CHECK(add_thread(3) && gate.signal() && gate.signal());
    CHECK(!scheduler::run(0) && length == 2 && order[0] == 1 && order[1] == 2);
    CHECK(threads[2].state == tasks::TaskState::Blocked);
    CHECK(threads[3].state == tasks::TaskState::Blocked);
    CHECK(gate.signal());
    CHECK(!scheduler::run(0) && length == 3 && order[2] == 3);
    CHECK(gate.signal() && scheduler::run(0));
    CHECK(workers_ok && length == 4 && order[3] == 4);
    return scheduler::reset();
}

bool check_cancellation()
{
    length = 0;
    CHECK(add_thread(0) && add_thread(1));
    CHECK(!scheduler::run(0) && length == 0);
    CHECK(scheduler::cancel_pending() && scheduler::task_count() == 0);
    // Con la cola vacía, dos señales se guardan para los próximos hilos.
    CHECK(gate.signal() && gate.signal());
    CHECK(add_thread(0) && add_thread(1));
    CHECK(scheduler::run(0) && workers_ok && length == 2);
    return scheduler::reset();
}

}  // namespace

extern "C" void semaphore_selftest(void)
{
    synchronization::Semaphore full{~uint32_t{0}};
    const bool passed = !full.wait() && !full.signal() && check_fifo() && check_cancellation();
    serial_write(passed ? "PASS semaforo: permisos, FIFO y cancelacion\n"
                        : "FAIL semaforo: permisos, FIFO y cancelacion\n");
    if (!passed) (void)scheduler::cancel_pending();
}
