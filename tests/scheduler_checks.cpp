#include "scheduler.h"

extern "C" {
#include "serial.h"

volatile uint32_t scheduler_probe_ready = 0;
int scheduler_preemption_registers(void);
}

namespace {

constexpr tasks::PCB process{3};
tasks::TCB queue_tasks[scheduler::ReadyQueue::capacity + 1];
tasks::TCB threads[3];
tasks::TCB register_threads[2];
char sequence[6];
size_t length = 0;
bool threads_ok = true;
bool registers_ok = false;

#define CHECK(expression) do { if (!(expression)) return false; } while (0)

bool check_queue()
{
    scheduler::ReadyQueue queue;
    CHECK(queue.size() == 0 && queue.pop() == nullptr);
    CHECK(!queue.contains(queue_tasks[0]));
    CHECK(!queue.push(queue_tasks[0]));
    for (tasks::TCB& task : queue_tasks) task.state = tasks::TaskState::Ready;
    for (size_t i = 0; i < queue.capacity; ++i) CHECK(queue.push(queue_tasks[i]));
    CHECK(!queue.push(queue_tasks[0]));
    CHECK(!queue.push(queue_tasks[queue.capacity]));
    CHECK(queue.size() == queue.capacity);
    CHECK(queue.contains(queue_tasks[0]) && !queue.contains(queue_tasks[queue.capacity]));

    for (size_t i = 0; i < 8; ++i) CHECK(queue.pop() == &queue_tasks[i]);
    CHECK(!queue.push(queue_tasks[8]));  // Duplicado incluso con espacio libre.
    for (size_t i = 0; i < 8; ++i) CHECK(queue.push(queue_tasks[i]));
    for (size_t i = 8; i < queue.capacity; ++i) CHECK(queue.pop() == &queue_tasks[i]);
    for (size_t i = 0; i < 8; ++i) CHECK(queue.pop() == &queue_tasks[i]);
    CHECK(queue.size() == 0 && queue.pop() == nullptr);
    CHECK(!queue.contains(queue_tasks[0]));
    queue_tasks[0].state = tasks::TaskState::Finished;
    CHECK(!queue.push(queue_tasks[0]));
    return true;
}

void empty_task() {}

bool check_capacity()
{
    CHECK(scheduler::reset());
    for (size_t i = 0; i <= scheduler::ReadyQueue::capacity; ++i) {
        // La prueba anterior solo usó los descriptores como elementos de la cola.
        queue_tasks[i].state = tasks::TaskState::Uninitialized;
        CHECK(tasks::initialize(queue_tasks[i], i + 20, process, empty_task));
    }
    for (size_t i = 0; i < scheduler::ReadyQueue::capacity; ++i)
        CHECK(scheduler::add(queue_tasks[i]));
    CHECK(!scheduler::add(queue_tasks[scheduler::ReadyQueue::capacity]));
    CHECK(!scheduler::reset());
    CHECK(scheduler::run(0));
    for (size_t i = 0; i < scheduler::task_count(); ++i)
        CHECK(scheduler::task_at(i)->task->state == tasks::TaskState::Finished);
    CHECK(scheduler::reset());
    return true;
}

void cooperative_worker(size_t index)
{
    volatile uint32_t counter = 20 + index;
    if (tasks::current() != &threads[index] || scheduler::run(0) ||
        scheduler::reset() || scheduler::add(threads[index])) threads_ok = false;
    sequence[length++] = 'A' + index;
    if (!tasks::yield() || counter != 20 + index) threads_ok = false;
    ++counter;
    if (tasks::current() != &threads[index] || counter != 21 + index) threads_ok = false;
    sequence[length++] = 'A' + index;
}

void worker_a() { cooperative_worker(0); }
void worker_b() { cooperative_worker(1); }
void worker_c() { cooperative_worker(2); }

bool check_cooperative()
{
    const tasks::TaskEntry entries[] = {worker_a, worker_b, worker_c};
    CHECK(scheduler::task_count() == 0 && scheduler::task_at(0) == nullptr);
    CHECK(scheduler::run(0));
    CHECK(tasks::initialize(queue_tasks[0], 1, process, empty_task));
    for (size_t repetition = 0; repetition < 2; ++repetition) {
        length = 0;
        CHECK(scheduler::reset());
        for (size_t i = 0; i < 3; ++i) {
            CHECK(tasks::initialize(threads[i], i + 1, process, entries[i]));
            CHECK(scheduler::add(threads[i]));
        }
        CHECK(!scheduler::add(threads[0]));
        CHECK(!scheduler::add(queue_tasks[0]));  // TID duplicado en otro descriptor.
        CHECK(!scheduler::run(3));  // IRQ todavía deshabilitadas durante esta prueba.
        CHECK(scheduler::run(0));
        CHECK(threads_ok && length == sizeof(sequence));
        for (size_t i = 0; i < length; ++i) CHECK(sequence[i] == "ABCABC"[i]);
        for (size_t i = 0; i < 3; ++i) {
            const scheduler::TaskInfo& info = *scheduler::task_at(i);
            CHECK(info.task == &threads[i] && info.task->state == tasks::TaskState::Finished);
            CHECK(info.dispatches == 2 && info.cpu_ticks == 0 && info.preemptions == 0);
        }
        CHECK(scheduler::task_at(3) == nullptr);
    }
    CHECK(scheduler::reset());
    return true;
}

void hold_registers() { registers_ok = scheduler_preemption_registers() != 0; }
void release_registers()
{
    while (scheduler_probe_ready != 1) {
        __asm__ volatile ("" : : : "memory");
    }
    scheduler_probe_ready = 2;
}

bool check_preemption_registers()
{
    CHECK(scheduler::reset());
    CHECK(tasks::initialize(register_threads[0], 40, process, hold_registers));
    CHECK(tasks::initialize(register_threads[1], 41, process, release_registers));
    CHECK(scheduler::add(register_threads[0]) && scheduler::add(register_threads[1]));
    CHECK(scheduler::run(1));
    CHECK(registers_ok && scheduler::task_at(0)->preemptions > 0);
    CHECK(scheduler::reset());
    return true;
}

}  // namespace

extern "C" void scheduler_selftest(void)
{
    const bool passed = check_queue() && check_capacity() && check_cooperative();
    serial_write(passed ? "PASS scheduler: cola y estados\n" : "FAIL scheduler: cola y estados\n");
}

extern "C" void scheduler_preemption_selftest(void)
{
    const bool passed = check_preemption_registers();
    serial_write(passed ? "PASS scheduler: registros bajo IRQ0\n" : "FAIL scheduler: registros bajo IRQ0\n");
}
