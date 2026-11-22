#include "deadlock.h"
#include "mutex.h"

extern "C" {
#include "irq.h"
}

namespace deadlock {
namespace {

constexpr size_t capacity = scheduler::ReadyQueue::capacity;
constexpr size_t no_owner = capacity;

struct Edge {
    size_t owner;
    Step step;
};

size_t capture_edges(Edge (&edges)[capacity])
{
    const uint32_t flags = irq_save();
    const size_t count = scheduler::task_count();
    for (size_t i = 0; i < count; ++i) {
        edges[i].owner = no_owner;
        const scheduler::TaskInfo& waiter = *scheduler::task_at(i);
        if (waiter.task->state != tasks::TaskState::Blocked || waiter.wait_queue == nullptr)
            continue;
        const synchronization::Mutex* mutex = waiter.wait_queue->mutex();
        const tasks::TCB* owner = mutex != nullptr ? mutex->owner() : nullptr;
        if (owner == nullptr) continue;
        for (size_t j = 0; j < count; ++j) {
            if (scheduler::task_at(j)->task == owner) {
                edges[i] = {j, {waiter.task->tid, owner->tid, mutex->name()}};
                break;
            }
        }
    }
    irq_restore(flags);
    return count;
}

}  // namespace

bool find_cycle(Cycle& cycle)
{
    cycle.length = 0;
    Edge edges[capacity];
    const size_t count = capture_edges(edges);
    for (size_t start = 0; start < count; ++start) {
        bool visited[capacity]{};
        size_t node = start;
        // Cada hilo espera como máximo un mutex, así que solo hay un sucesor.
        while (node != no_owner && !visited[node]) {
            visited[node] = true;
            node = edges[node].owner;
        }
        if (node == no_owner) continue;

        const size_t first = node;
        do {
            cycle.steps[cycle.length++] = edges[node].step;
            node = edges[node].owner;
        } while (node != first);
        return true;
    }
    return false;
}

}  // namespace deadlock
