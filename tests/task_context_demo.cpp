extern "C" {
#include "serial.h"
}

#include "tasks.h"

extern "C" bool task_context_check_registers(uint32_t marker);

extern "C" bool task_context_yield_for_test()
{
    return tasks::yield();
}

namespace {

using tasks::TaskState;
using tasks::TCB;

constexpr tasks::PCB kernel_process{1};
TCB task_a;
TCB task_b;
bool counters_ok = true;

void count_on_stack(const TCB& task, uint32_t initial, const char* first, const char* second)
{
    volatile uint32_t counter = initial;
    const auto address = reinterpret_cast<uint32_t>(&counter);
    const auto stack_bottom = reinterpret_cast<uint32_t>(task.stack);
    const auto stack_top = stack_bottom + sizeof(task.stack);
    if (task.state != TaskState::Running || address < stack_bottom ||
        address > stack_top - sizeof(counter)) {
        counters_ok = false;
        return;
    }

    serial_write(first);
    if (!task_context_check_registers(initial) || task.state != TaskState::Running ||
        counter != initial) {
        counters_ok = false;
        return;
    }

    ++counter;
    if (counter != initial + 1) {
        counters_ok = false;
        return;
    }
    serial_write(second);
}

void run_a() { count_on_stack(task_a, 10, "A1\n", "A2\n"); }
void run_b() { count_on_stack(task_b, 20, "B1\n", "B2\n"); }

bool step(TCB& task, TaskState expected)
{
    return tasks::resume(task) && task.state == expected;
}

}  // namespace

extern "C" void task_context_demo(void)
{
    serial_write("contexto: inicio\n");
    const bool passed = tasks::initialize(task_a, 1, kernel_process, run_a) &&
                        tasks::initialize(task_b, 2, kernel_process, run_b) &&
                        step(task_a, TaskState::Ready) && step(task_b, TaskState::Ready) &&
                        step(task_a, TaskState::Finished) && step(task_b, TaskState::Finished) &&
                        counters_ok && !tasks::resume(task_a) && !tasks::resume(task_b);
    serial_write(passed ? "PASS contexto\n" : "FAIL contexto\n");
}
