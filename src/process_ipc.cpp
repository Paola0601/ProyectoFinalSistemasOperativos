#include "process_internal.h"
extern "C" {
#include "irq.h"
#include "string.h"
}
namespace processes {
int send(uint32_t pid,const char* text)
{
    if(!text || !*text) return INVALID;
    size_t size=0;while(size<message_size && text[size]) ++size;
    if(size==message_size) return TOO_LONG;
    uint32_t flags=irq_save();
    detail::Record* r=detail::find(pid);
    if(!r) {irq_restore(flags);return NOT_FOUND;}
    detail::refresh(*r);
    if(r->stop || r->pcb.state==tasks::ProcessState::Exited ||
       r->pcb.state==tasks::ProcessState::Killed) {irq_restore(flags);return CLOSED;}
    if(r->count==message_capacity) {irq_restore(flags);return FULL;}
    Message& message=r->inbox[(r->head+r->count)%message_capacity];
    message.sender=current_pid();
    memcpy(message.text,text,size+1);
    ++r->count; r->pcb.messages=r->count;
    if(!r->readers.empty()) (void)scheduler::wake_one(r->readers);
    irq_restore(flags);
    return OK;
}
int receive(Message& message)
{
    detail::Record* r=detail::current();
    if(!r) return INVALID;
    const size_t thread=tasks::current()==&r->threads[1] ? 1 : 0;
    const uint32_t flags=irq_save();
    while(!r->count && !r->stop) {
        r->waiting[thread]=detail::Wait::Message;
        if(!scheduler::block_current(&r->readers)) {
            r->waiting[thread]=detail::Wait::None;irq_restore(flags);return BUSY;
        }
    }
    r->waiting[thread]=detail::Wait::None;
    if(r->stop) {irq_restore(flags);return CLOSED;}
    message=r->inbox[r->head];
    r->head=(r->head+1)%message_capacity;
    --r->count; r->pcb.messages=r->count;
    irq_restore(flags);
    return OK;
}
}
