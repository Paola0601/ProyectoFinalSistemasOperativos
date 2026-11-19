#ifndef MINIOS_READY_QUEUE_H
#define MINIOS_READY_QUEUE_H

#include "tasks.h"

namespace scheduler {

// Cola FIFO. El planificador deshabilita IRQ al compartirla con los handlers.
class ReadyQueue {
public:
    static constexpr size_t capacity = 16;

    bool push(tasks::TCB& task)
    {
        if (task.state != tasks::TaskState::Ready || count_ == capacity) return false;
        if (contains(task)) return false;
        entries_[(head_ + count_) % capacity] = &task;
        ++count_;
        return true;
    }

    tasks::TCB* pop()
    {
        if (count_ == 0) return nullptr;
        tasks::TCB* task = entries_[head_];
        entries_[head_] = nullptr;
        head_ = (head_ + 1) % capacity;
        --count_;
        return task;
    }

    size_t size() const { return count_; }

    bool contains(const tasks::TCB& task) const
    {
        for (size_t i = 0; i < count_; ++i) {
            if (entries_[(head_ + i) % capacity] == &task) return true;
        }
        return false;
    }

private:
    tasks::TCB* entries_[capacity]{};
    size_t head_ = 0;
    size_t count_ = 0;
};

}  // namespace scheduler

#endif
