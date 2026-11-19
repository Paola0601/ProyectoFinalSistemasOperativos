#include "scheduler.h"

extern "C" {
#include "console.h"
#include "irq.h"
#include "pit.h"
#include "shell.h"
}

namespace {

constexpr tasks::PCB example_process{2};
constexpr tasks::PCB blocking_process{5};
constexpr uint32_t example_quantum = 3;
tasks::TCB workers[3];
char trace[9];
size_t trace_length = 0;
bool checks_ok = true;

void worker(size_t index)
{
    volatile uint32_t counter = 100 * (index + 1);
    const uint32_t address = reinterpret_cast<uint32_t>(&counter);
    const uint32_t bottom = reinterpret_cast<uint32_t>(tasks::stack_begin(workers[index]));
    if (address < bottom || address > bottom + sizeof(workers[index].stack) - sizeof(counter)) {
        checks_ok = false;
        return;
    }

    for (size_t step = 0; step < 3; ++step) {
        const uint32_t flags = irq_save();
        if (trace_length < sizeof(trace)) trace[trace_length++] = 'A' + index;
        else checks_ok = false;
        irq_restore(flags);

        // Consume CPU. IRQ0 debe interrumpir este bucle para ejecutar otro hilo.
        const uint32_t start = pit_ticks();
        while (pit_ticks() - start < example_quantum + 1) {
            __asm__ volatile ("" : : : "memory");
        }
        if (tasks::current() != &workers[index] || counter != 100 * (index + 1) + step)
            checks_ok = false;
        ++counter;
    }
}

void worker_a() { worker(0); }
void worker_b() { worker(1); }
void worker_c() { worker(2); }

void print_number(uint32_t value)
{
    char digits[10];
    size_t length = 0;
    do {
        digits[length++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (length) console_putc(digits[--length]);
}

const char* state_name(tasks::TaskState state)
{
    switch (state) {
    case tasks::TaskState::Uninitialized: return "Uninitialized";
    case tasks::TaskState::Ready: return "Ready";
    case tasks::TaskState::Running: return "Running";
    case tasks::TaskState::Finished: return "Finished";
    case tasks::TaskState::Blocked: return "Blocked";
    }
    return "Desconocido";
}

void tasks_command(const char* args)
{
    if (*args) { console_line("Uso: tasks"); return; }
    if (scheduler::task_count() == 0) { console_line("Sin tareas registradas"); return; }
    console_line("PID TID Estado Turnos Ticks Desalojos");
    for (size_t i = 0; i < scheduler::task_count(); ++i) {
        const scheduler::TaskInfo& info = *scheduler::task_at(i);
        print_number(info.task->process->pid); console_putc(' ');
        print_number(info.task->tid); console_putc(' ');
        console_write(state_name(info.task->state)); console_putc(' ');
        print_number(info.dispatches); console_putc(' ');
        print_number(info.cpu_ticks); console_putc(' ');
        print_number(info.preemptions); console_putc('\n');
    }
}

bool prepare_example(const tasks::TaskEntry* entries, size_t count, const tasks::PCB& process)
{
    if (!scheduler::reset()) {
        console_line("ERROR: hay tareas pendientes en el planificador");
        return false;
    }
    checks_ok = true;
    trace_length = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!tasks::initialize_dynamic(workers[i], i + 1, process, entries[i]) ||
            !scheduler::add(workers[i])) {
            const bool released = workers[i].stack_frame == 0 || tasks::release_stack(workers[i]);
            const bool canceled = scheduler::cancel_pending();
            console_line(released && canceled ? "ERROR: no se pudieron preparar las pilas de los hilos"
                                             : "FAIL scheduler: no se pudieron devolver las pilas");
            return false;
        }
    }
    return true;
}

void schedtest_command(const char* args)
{
    if (*args) { console_line("Uso: schedtest"); return; }
    const tasks::TaskEntry entries[] = {worker_a, worker_b, worker_c};
    if (!prepare_example(entries, 3, example_process)) return;

    console_line("Round Robin: 3 hilos, quantum de 3 ticks");
    bool passed = scheduler::run(example_quantum) && checks_ok && trace_length == sizeof(trace);
    console_write("Secuencia: ");
    for (size_t i = 0; i < trace_length; ++i) console_putc(trace[i]);
    console_putc('\n');
    for (size_t i = 0; i < 3; ++i) {
        const scheduler::TaskInfo& info = *scheduler::task_at(i);
        if (workers[i].state != tasks::TaskState::Finished || workers[i].stack_frame != 0 ||
            info.preemptions == 0)
            passed = false;
    }
    tasks_command("");
    console_line(passed ? "PASS scheduler" : "FAIL scheduler");
    if (!passed) (void)scheduler::cancel_pending();
}

void waiting_worker()
{
    volatile uint32_t counter = 73;
    // Mantener IF=0 también comprueba que el bloqueo conserva las banderas.
    const uint32_t flags = irq_save();
    trace[trace_length++] = 'W';
    if (!scheduler::block_current() || counter != 73 || tasks::current() != &workers[0])
        checks_ok = false;
    trace[trace_length++] = 'R';
    ++counter;
    irq_restore(flags);
    const uint32_t start = pit_ticks();
    if (!scheduler::sleep_ticks(2) || pit_ticks() - start < 2 || counter != 74)
        checks_ok = false;
    trace[trace_length++] = 'T';
}

void notifying_worker()
{
    const uint32_t flags = irq_save();
    if (workers[0].state != tasks::TaskState::Blocked || workers[0].stack_frame == 0 ||
        !workers[0].scheduled) checks_ok = false;
    trace[trace_length++] = 'S';
    if (!scheduler::wake(workers[0]) || scheduler::wake(workers[0])) checks_ok = false;
    irq_restore(flags);
}

void blocktest_command(const char* args)
{
    if (*args) { console_line("Uso: blocktest"); return; }
    const tasks::TaskEntry entries[] = {waiting_worker, notifying_worker};
    if (!prepare_example(entries, 2, blocking_process)) return;
    console_line("Bloqueo, despertar y reposo por 2 ticks");
    bool passed = scheduler::run(example_quantum) && checks_ok && trace_length == 4;
    console_write("Secuencia: ");
    for (size_t i = 0; i < trace_length; ++i) {
        console_putc(trace[i]);
        if (trace[i] != "WSRT"[i]) passed = false;
    }
    console_putc('\n');
    for (size_t i = 0; i < 2; ++i) {
        if (workers[i].state != tasks::TaskState::Finished || workers[i].stack_frame != 0)
            passed = false;
    }
    tasks_command("");
    console_line(passed ? "PASS blocktest" : "FAIL blocktest");
    if (!passed) (void)scheduler::cancel_pending();
}

}  // namespace

extern "C" int scheduler_commands_init(void)
{
    static const shell_command commands[] = {
        {"tasks", "muestra estados y turnos de los hilos registrados", tasks_command},
        {"schedtest", "prueba Round Robin preventivo con 3 hilos", schedtest_command},
        {"blocktest", "prueba bloqueo, despertar y reposo de hilos", blocktest_command},
    };
    for (const shell_command& command : commands) {
        const int result = shell_register_command(&command);
        if (result != SHELL_REGISTER_OK) return result;
    }
    return SHELL_REGISTER_OK;
}
