#include "scheduler.h"
#include "frames.h"

extern "C" {
#include "serial.h"
}

namespace {

constexpr tasks::PCB process{4};
tasks::TCB threads[2];
tasks::TCB pending[2];
bool stack_checks_ok = true;

#define CHECK(expression) do { if (!(expression)) return false; } while (0)

// Mantiene una lista en los propios frames para probar agotamiento sin un heap.
class FrameChain {
public:
    ~FrameChain()
    {
        while (head_ != 0) (void)release_one();
    }

    uint32_t take_remaining()
    {
        uint32_t count = 0;
        while (uint32_t frame = frames_alloc()) {
            *reinterpret_cast<uint32_t*>(frame) = head_;
            head_ = frame;
            ++count;
        }
        return count;
    }

    bool release_one()
    {
        if (head_ == 0) return false;
        const uint32_t frame = head_;
        head_ = *reinterpret_cast<const uint32_t*>(frame);
        return frames_free(frame) != 0;
    }

private:
    uint32_t head_ = 0;
};

void worker()
{
    tasks::TCB& task = *tasks::current();
    volatile uint32_t counter = task.tid;
    const uint32_t address = reinterpret_cast<uint32_t>(&counter);
    const uint32_t bottom = reinterpret_cast<uint32_t>(tasks::stack_begin(task));
    if (task.stack_frame == 0 || address < bottom || address > bottom + FRAME_SIZE - sizeof(counter) ||
        tasks::release_stack(task)) stack_checks_ok = false;
    if (!tasks::yield() || counter != task.tid) stack_checks_ok = false;
}

bool check_dynamic_stacks()
{
    CHECK(scheduler::reset());
    for (size_t i = 0; i < 2; ++i) {
        CHECK(tasks::initialize_dynamic(threads[i], i + 50, process, worker));
        CHECK(threads[i].stack_frame != 0 && threads[i].stack_frame % FRAME_SIZE == 0);
        CHECK(scheduler::add(threads[i]));
        CHECK(!tasks::release_stack(threads[i]));
        CHECK(!tasks::initialize(threads[i], i + 60, process, worker));
    }
    const uint32_t first = threads[0].stack_frame;
    const uint32_t second = threads[1].stack_frame;
    CHECK(first != second);
    CHECK(scheduler::run(0) && stack_checks_ok);
    for (const tasks::TCB& task : threads)
        CHECK(task.state == tasks::TaskState::Finished && task.stack_frame == 0 && !task.scheduled);
    CHECK(frames_free(first) == FALSE && frames_free(second) == FALSE);
    CHECK(scheduler::reset());
    return true;
}

bool check_exhaustion()
{
    FrameChain occupied;
    CHECK(occupied.take_remaining() > 2);
    CHECK(frames_alloc() == 0);
    CHECK(!tasks::initialize_dynamic(pending[0], 70, process, worker));
    CHECK(pending[0].state == tasks::TaskState::Uninitialized && pending[0].stack_frame == 0);

    // Solo alcanza para el primer hilo. Cancelarlo debe permitir recuperar su frame.
    CHECK(occupied.release_one());
    CHECK(tasks::initialize_dynamic(pending[0], 70, process, worker));
    CHECK(scheduler::add(pending[0]));
    CHECK(!tasks::initialize_dynamic(pending[1], 71, process, worker));
    CHECK(!tasks::release_stack(pending[0]));
    CHECK(scheduler::cancel_pending());
    CHECK(pending[0].state == tasks::TaskState::Finished && pending[0].stack_frame == 0);
    CHECK(scheduler::task_count() == 0);
    const uint32_t recovered = frames_alloc();
    CHECK(recovered != 0 && frames_free(recovered));
    return true;
}

}  // namespace

extern "C" void scheduler_memory_selftest(void)
{
    const bool passed = check_dynamic_stacks() && check_exhaustion();
    serial_write(passed ? "PASS scheduler: pilas en frames\n" : "FAIL scheduler: pilas en frames\n");
}
