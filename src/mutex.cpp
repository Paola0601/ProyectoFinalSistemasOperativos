#include "mutex.h"

extern "C" {
#include "irq.h"
}

namespace synchronization {

void Mutex::assign_owner(tasks::TCB& task)
{
    owner_ = &task;
    next_owned_ = task.owned_mutexes_;
    task.owned_mutexes_ = this;
}

void Mutex::clear_owner()
{
    Mutex** link = &owner_->owned_mutexes_;
    while (*link != this) link = &(*link)->next_owned_;
    *link = next_owned_;
    next_owned_ = nullptr;
    owner_ = nullptr;
}

bool Mutex::lock()
{
    tasks::TCB* task = tasks::current();
    if (task == nullptr || !task->scheduled) return false;

    const uint32_t flags = irq_save();
    bool acquired = false;
    if (owner_ == nullptr) {
        assign_owner(*task);
        acquired = true;
    } else if (owner_ != task) {
        waiters_.mutex_ = this;
        acquired = scheduler::block_current(&waiters_);
    }
    irq_restore(flags);
    return acquired;
}

bool Mutex::release()
{
    tasks::TCB* successor = waiters_.front();
    if (successor != nullptr && !scheduler::wake_one(waiters_)) return false;
    clear_owner();
    // El sucesor ya es dueño cuando vuelva a ejecutarse.
    if (successor != nullptr) assign_owner(*successor);
    return true;
}

bool Mutex::unlock()
{
    const uint32_t flags = irq_save();
    const bool released = owner_ != nullptr && owner_ == tasks::current() && release();
    irq_restore(flags);
    return released;
}

bool Mutex::release_owned_by(tasks::TCB& task)
{
    while (task.owned_mutexes_ != nullptr) {
        if (!task.owned_mutexes_->release()) return false;
    }
    return true;
}

void Mutex::discard_owned_by(tasks::TCB& task)
{
    while (task.owned_mutexes_ != nullptr) task.owned_mutexes_->clear_owner();
}

}  // namespace synchronization
