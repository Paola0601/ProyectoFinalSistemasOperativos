#include "process_internal.h"
extern "C" {
#include "console.h"
#include "frames.h"
#include "irq.h"
#include "pit.h"
#include "string.h"
}
namespace processes { namespace detail {
Record records[capacity];
bool running = false;
bool group_open = false;

Record* find(uint32_t pid)
{
    for (Record& r : records) if (r.used && r.pcb.pid == pid) return &r;
    return nullptr;
}
Record* current()
{
    const tasks::TCB* task = tasks::current();
    if (!task) return nullptr;
    for (Record& r : records) if (r.used && task->process == &r.pcb) return &r;
    return nullptr;
}
static void number(uint32_t n)
{
    char digits[10]; size_t i=0;
    do { digits[i++]='0'+n%10; n/=10; } while(n);
    while(i) console_putc(digits[--i]);
}
void print(Record& r, const char* text)
{
    uint32_t flags=irq_save();
    console_putc('['); number(r.pcb.pid); console_write("] "); console_line(text);
    irq_restore(flags);
}
void print_value(Record& r, const char* label, uint32_t value)
{
    uint32_t flags=irq_save();
    console_putc('['); number(r.pcb.pid); console_write("] ");
    console_write(label); number(value); console_putc('\n');
    irq_restore(flags);
}
void refresh(Record& r)
{
    if (!r.used || !r.admitted) return;
    bool all=true, ready=false, active=false;
    for (size_t i=0;i<r.pcb.thread_count;i++) {
        const auto state=r.threads[i].state;
        all &= state==tasks::TaskState::Finished;
        ready |= state==tasks::TaskState::Ready;
        active |= state==tasks::TaskState::Running;
    }
    if (all) {
        r.pcb.state=r.stop ? tasks::ProcessState::Killed : tasks::ProcessState::Exited;
        if (!r.finished_recorded) {
            r.pcb.finished_tick=pit_ticks();
            r.finished_recorded=true;
        }
    } else if (active) r.pcb.state=tasks::ProcessState::Running;
    else if (ready) r.pcb.state=tasks::ProcessState::Ready;
    else r.pcb.state=tasks::ProcessState::Blocked;
    if (group_open || running) {
        r.cpu_ticks=r.dispatches=0;
        for(size_t i=0;i<scheduler::task_count();i++) {
            const scheduler::TaskInfo& info=*scheduler::task_at(i);
            if(info.task->process==&r.pcb) {
                r.cpu_ticks+=info.cpu_ticks;
                r.dispatches+=info.dispatches;
            }
        }
    }
}
bool pause(Record& r,uint32_t ticks)
{
    const size_t index=tasks::current()==&r.threads[1] ? 1 : 0;
    r.waiting[index]=Wait::Timer;
    bool ok=scheduler::sleep_ticks(ticks);
    r.waiting[index]=Wait::None;
    return ok && !r.stop;
}
void entry()
{
    Record* r=current();
    if(!r) return;
    if(!r->stop) execute(*r);
}
} }
namespace processes {
using namespace detail;
namespace {
uint32_t next_pid=100;
tasks::TCB observer;
constexpr tasks::PCB kernel_process{0};

bool ended(const Record& r)
{
    return r.pcb.state==tasks::ProcessState::Exited || r.pcb.state==tasks::ProcessState::Killed;
}
bool useful_work_remains()
{
    for(Record& r:records) if(r.used && r.admitted) {
        refresh(r);
        if(ended(r)) continue;
        for(size_t i=0;i<r.pcb.thread_count;i++)
            if(r.threads[i].state==tasks::TaskState::Ready ||
               r.threads[i].state==tasks::TaskState::Running ||
               r.waiting[i]==Wait::Timer) return true;
    }
    return false;
}
void observe()
{
    for(;;) {
        print_table();
        if(!useful_work_remains()) return;
        if(!scheduler::sleep_ticks(25)) return;
    }
}
void release_data(Record& r)
{
    if(r.pcb.data_frame) {
        r.last_progress=*reinterpret_cast<uint32_t*>(r.pcb.data_frame);
        if(frames_free(r.pcb.data_frame)) r.pcb.data_frame=0;
    }
}
void harvest()
{
    for(Record& r:records) if(r.used && r.admitted) {
        refresh(r);
        if(ended(r)) {
            release_data(r);
            r.count=0; r.head=0; r.pcb.messages=0;
        }
    }
}
int setup_failed()
{
    for(Record& r:records) if(r.used && !ended(r))
        for(size_t i=0;i<r.pcb.thread_count;i++)
            if(r.threads[i].stack_frame && !r.threads[i].scheduled)
                (void)tasks::release_stack(r.threads[i]);
    if(observer.stack_frame && !observer.scheduled) (void)tasks::release_stack(observer);
    const bool canceled=scheduler::cancel_pending();
    for(Record& r:records) if(r.used && !ended(r)) {
        r.admitted=false;
        r.pcb.state=tasks::ProcessState::Exited;
        r.pcb.exit_code=NO_MEMORY;
        r.pcb.finished_tick=pit_ticks();
        r.finished_recorded=true;
        release_data(r);
        r.count=0; r.pcb.messages=0;
    }
    group_open=false;
    return canceled ? NO_MEMORY : BUSY;
}
}
const char* state_name(tasks::ProcessState state)
{
    switch(state) {
    case tasks::ProcessState::New:return "New";
    case tasks::ProcessState::Ready:return "Ready";
    case tasks::ProcessState::Running:return "Running";
    case tasks::ProcessState::Blocked:return "Blocked";
    case tasks::ProcessState::Exited:return "Exited";
    case tasks::ProcessState::Killed:return "Killed";
    }
    return "?";
}
int create(const char* program,const char* arguments,uint32_t& pid)
{
    if(!program || !arguments) return INVALID;
    if(tasks::current() || running || group_open) return BUSY;
    Record* slot=nullptr;
    for(Record& r:records) if(!r.used) {slot=&r;break;}
    if(!slot) for(Record& r:records) if(ended(r)) {slot=&r;break;}
    if(!slot) return FULL;
    if(next_pid>0x3FFFFFFEu) return FULL;
    // Validar en el slot solo si ya esta fuera del scheduler.
    uint32_t frame=frames_alloc_below(0x40000000u);
    if(!frame) return NO_MEMORY;
    int valid=prepare_program(*slot,program,arguments);
    if(valid!=OK) { (void)frames_free(frame); return valid; }
    memset(reinterpret_cast<void*>(frame),0,FRAME_SIZE);
    slot->pcb={next_pid++};
    slot->pcb.managed=true;
    slot->pcb.name=slot->name;
    slot->pcb.thread_count=slot->program==Program::Threads ? 2 : 1;
    slot->pcb.data_frame=frame;
    slot->pcb.created_tick=pit_ticks();
    slot->pcb.state=tasks::ProcessState::Ready;
    slot->used=true; slot->admitted=false; slot->stop=false;
    slot->finished_recorded=false; slot->last_progress=0;
    slot->cpu_ticks=slot->dispatches=0;
    slot->head=slot->count=0;
    slot->waiting[0]=slot->waiting[1]=Wait::None;
    pid=slot->pcb.pid;
    return OK;
}
int inspect(uint32_t pid,Info& info)
{
    uint32_t flags=irq_save();
    Record* r=find(pid);
    if(!r) {irq_restore(flags);return NOT_FOUND;}
    refresh(*r);
    info.pcb=r->pcb;
    info.cpu_ticks=r->cpu_ticks; info.dispatches=r->dispatches;
    info.progress=r->pcb.data_frame ? *reinterpret_cast<uint32_t*>(r->pcb.data_frame) : r->last_progress;
    irq_restore(flags);
    return OK;
}
uint32_t current_pid()
{
    Record* r=current();
    return r ? r->pcb.pid : 0;
}
void print_table()
{
    uint32_t flags=irq_save();
    console_line("PID PPID PROGRAMA ESTADO HILOS TICKS TURNOS MSG EXIT");
    bool any=false;
    for(Record& r:records) if(r.used) {
        any=true; refresh(r);
        number(r.pcb.pid); console_putc(' '); number(r.pcb.parent_pid); console_putc(' ');
        console_write(r.name); console_putc(' '); console_write(state_name(r.pcb.state));
        console_putc(' ');number(r.pcb.thread_count);
        console_putc(' ');number(r.cpu_ticks);
        console_putc(' ');number(r.dispatches);
        console_putc(' ');number(r.pcb.messages);
        console_putc(' ');
        if(r.pcb.exit_code<0) {console_putc('-');number(static_cast<uint32_t>(-r.pcb.exit_code));}
        else number(r.pcb.exit_code);
        console_putc('\n');
    }
    if(!any) console_line("Sin procesos administrados");
    irq_restore(flags);
}
int start(bool monitor)
{
    if(running || tasks::current()) return BUSY;
    bool jobs=false;
    for(Record& r:records) if(r.used && !ended(r)) jobs=true;
    if(!jobs) return OK;
    if(!group_open) {
        if(!scheduler::reset()) return BUSY;
        for(Record& r:records) if(r.used && !ended(r)) {
            for(size_t i=0;i<r.pcb.thread_count;i++) {
                if(!tasks::initialize_dynamic(r.threads[i],r.pcb.pid*4+i,r.pcb,entry) ||
                   !scheduler::add(r.threads[i])) return setup_failed();
            }
            r.admitted=true;
        }
        if(monitor) {
            if(!tasks::initialize_dynamic(observer,0xFFFFFFFDu,kernel_process,observe) ||
               !scheduler::add(observer)) return setup_failed();
        }
        group_open=true;
    }
    running=true;
    const bool completed=scheduler::run(3);
    harvest();
    running=false;
    if(completed) {
        if(!scheduler::reset()) return BUSY;
        group_open=false;
        return OK;
    }
    return WAITING;
}
int terminate(uint32_t pid)
{
    if(running || tasks::current()) return BUSY;
    Record* r=find(pid);
    if(!r) return NOT_FOUND;
    if(ended(*r)) return CLOSED;
    r->stop=true; r->pcb.exit_code=-9;
    if(!r->admitted) {
        r->pcb.state=tasks::ProcessState::Killed;
        r->pcb.finished_tick=pit_ticks();
        r->finished_recorded=true;
        release_data(*r);
        r->count=0;r->pcb.messages=0;
        return OK;
    }
    uint32_t flags=irq_save();
    while(!r->readers.empty()) if(!scheduler::wake_one(r->readers)) break;
    for(size_t i=0;i<r->pcb.thread_count;i++)
        if(r->threads[i].state==tasks::TaskState::Blocked) (void)scheduler::wake(r->threads[i]);
    irq_restore(flags);
    return OK;
}
}
