#include "process_internal.h"
extern "C" {
#include "console.h"
#include "frames.h"
#include "irq.h"
#include "pit.h"
#include "string.h"
#include "ramfs.h"
}
namespace processes { namespace detail {
Record records[PROCESS_SUMMARY_SLOTS];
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
    if (!r.native_step && (group_open || running)) {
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

Record* free_slot(bool application = false)
{
    Record* first = records + (application ? capacity : 0);
    Record* last = records + (application ? PROCESS_SUMMARY_SLOTS : capacity);
    for (Record* record = first; record != last; ++record) if (!record->used) return record;
    for (Record* record = first; record != last; ++record)
        if ((record->pcb.state == tasks::ProcessState::Exited ||
             record->pcb.state == tasks::ProcessState::Killed) &&
            (!group_open || record->native_step) &&
            !record->threads[0].scheduled && !record->threads[1].scheduled) return record;
    return nullptr;
}

void native_entry()
{
    Record* record = current();
    if (!record) return;
    while (!record->native_closing) {
        record->native_step(record->native_context);
        if (record->native_closing || !tasks::yield()) break;
    }
}
void pinky_native(void*)
{
    Record* r = current();
    execute(*r);
    r->native_closing = true;
}

void background_count(void*)
{
    Record* record = current();
    if (++record->last_progress >= record->amount) record->native_closing = true;
}
tasks::TCB observer;
constexpr tasks::PCB kernel_process{0};

bool ended(const Record& r)
{
    return r.pcb.state==tasks::ProcessState::Exited || r.pcb.state==tasks::ProcessState::Killed;
}
bool useful_work_remains()
{
    for(Record& r:records) if(r.used && r.admitted && !r.native_step) {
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
    for(Record& r:records) if(r.used && r.admitted && !r.native_step) {
        refresh(r);
        if(ended(r)) {
            release_data(r);
            r.count=0; r.head=0; r.pcb.messages=0;
        }
    }
}
int setup_failed()
{
    for(Record& r:records) if(r.used && !r.native_step && !ended(r))
        for(size_t i=0;i<r.pcb.thread_count;i++)
            if(r.threads[i].stack_frame && !r.threads[i].scheduled)
                (void)tasks::release_stack(r.threads[i]);
    if(observer.stack_frame && !observer.scheduled) (void)tasks::release_stack(observer);
    const bool canceled=scheduler::cancel_pending();
    for(Record& r:records) if(r.used && !r.native_step && !ended(r)) {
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
    Record* slot=free_slot();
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
    slot->native_step=nullptr; slot->native_context=nullptr; slot->native_closing=false;
    slot->used=true; slot->admitted=false; slot->stop=false;
    slot->finished_recorded=false; slot->last_progress=0;
    slot->cpu_ticks=slot->dispatches=0;
    slot->head=slot->count=0;
    slot->waiting[0]=slot->waiting[1]=Wait::None;
    pid=slot->pcb.pid;
    return OK;
}
uint32_t native_create(const char* name, void (*step)(void*), void* context, bool application = false)
{
    if (!name || !step || strlen(name) >= sizeof(Record::name) ||
        running || tasks::current() || next_pid > 0x3ffffffeu) return 0;
    Record* record = free_slot(application);
    if (!record) return 0;
    /* initialize_dynamic no publica el proceso hasta que la pila existe. */
    if (!tasks::initialize_dynamic(record->threads[0], next_pid * 4, record->pcb, native_entry))
        return 0;
    memcpy(record->name, name, strlen(name) + 1);
    record->pcb = {next_pid++};
    record->pcb.name = record->name;
    record->pcb.thread_count = 1;
    record->pcb.managed = true;
    record->pcb.created_tick = pit_ticks();
    record->pcb.state = tasks::ProcessState::Ready;
    record->native_step = step;
    record->native_context = context;
    record->native_closing = false;
    record->native_app = application;
    record->used = record->admitted = true;
    record->stop = record->finished_recorded = false;
    record->cpu_ticks = record->dispatches = record->last_progress = 0;
    record->head = record->count = 0;
    record->input_started = record->input_wait = record->input_value = 0;
    return record->pcb.pid;
}

int native_turn(uint32_t pid)
{
    Record* record = find(pid);
    if (!record || !record->native_step || ended(*record)) return 0;
    uint32_t start_tick = pit_ticks();
    record->pcb.state = tasks::ProcessState::Running;
    if (!tasks::resume(record->threads[0])) { refresh(*record); return 0; }
    record->dispatches++;
    record->cpu_ticks += pit_ticks() - start_tick;
    refresh(*record);
    if (ended(*record)) {
        (void)tasks::release_stack(record->threads[0]);
        record->native_context = nullptr;
    }
    return 1;
}

void native_close(uint32_t pid)
{
    Record* record = find(pid);
    if (!record || !record->native_step || ended(*record)) return;
    record->native_closing = true;
    if (record->threads[0].state == tasks::TaskState::Blocked) {
        record->input_wait += pit_ticks() - record->input_started;
        (void)tasks::wake_native(record->threads[0]);
    }
    (void)native_turn(pid);
}

uint32_t create_counter_background(uint32_t count)
{
    uint32_t pid = native_create("counter", background_count, nullptr);
    if (!pid) return 0;
    Record* record = find(pid);
    record->amount = count;
    record->next_turn = pit_ticks();
    return pid;
}

void step_background()
{
    uint32_t now = pit_ticks();
    for (Record& r: records) {
        if (r.native_step != background_count || ended(r) ||
            static_cast<int32_t>(now - r.next_turn) < 0) continue;
        r.next_turn = now + 50;
        (void)native_turn(r.pcb.pid);
    }
}

int terminate_from_window(uint32_t pid)
{
    Record* r = find(pid);
    if (!r) return NOT_FOUND;
    if (ended(*r)) return CLOSED;
    // TERM no ejecuta un grupo del planificador mientras dibuja el escritorio.
    if (r->admitted && !r->native_step) return BUSY;
    return terminate(pid);
}

void stop_background()
{
    for (Record& r: records)
        if ((r.native_step == background_count || r.native_step == pinky_native) && !ended(r))
            (void)terminate(r.pcb.pid);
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
int summary_at(size_t slot, process_summary* out)
{
    if (!out || slot >= PROCESS_SUMMARY_SLOTS || !records[slot].used) return 0;
    uint32_t flags = irq_save();
    Record& record = records[slot];
    refresh(record);
    int background = record.native_step == background_count || record.native_step == pinky_native;
    uint32_t now = pit_ticks();
    uint32_t elapsed = (record.finished_recorded ? record.pcb.finished_tick : now) - record.pcb.created_tick;
    uint32_t input_wait = record.native_step == pinky_native ? record.input_wait : 0;
    if (record.native_step == pinky_native && record.pcb.state == tasks::ProcessState::Blocked)
        input_wait += now - record.input_started;
    uint32_t owned_frames = record.pcb.data_frame != 0;
    for (unsigned i = 0; i < record.pcb.thread_count; ++i)
        owned_frames += record.threads[i].stack_frame != 0;
    *out = {record.pcb.pid, record.cpu_ticks, record.dispatches,
            record.pcb.parent_pid, static_cast<uint32_t>(record.pcb.thread_count), elapsed, input_wait, owned_frames * (FRAME_SIZE / 1024), record.name,
            record.native_step && !background && !record.native_app, background,
             record.native_step && record.native_app, state_name(record.pcb.state)};
    irq_restore(flags);
    return 1;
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
    for(Record& r:records) if(r.used && !r.native_step && !ended(r)) jobs=true;
    if(!jobs) return OK;
    if(!group_open) {
        if(!scheduler::reset()) return BUSY;
        for(Record& r:records) if(r.used && !r.native_step && !ended(r)) {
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
    if (r->native_step) { native_close(pid); return OK; }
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

extern "C" int process_summary_at(size_t slot, struct process_summary* out)
{
    return processes::summary_at(slot, out);
}


extern "C" uint32_t process_native_create(const char* name, void (*step)(void*), void* context, int application)
{
    return processes::native_create(name, step, context, application);
}
extern "C" int process_native_turn(uint32_t pid)
{
    return processes::native_turn(pid);
}
extern "C" int process_native_alive(uint32_t pid)
{
    const auto* record = processes::detail::find(pid);
    return record && record->native_step &&
           record->pcb.state != tasks::ProcessState::Exited &&
           record->pcb.state != tasks::ProcessState::Killed;
}
extern "C" void process_native_close(uint32_t pid)
{
    processes::native_close(pid);
}

extern "C" void process_background_step(void) { processes::step_background(); }
extern "C" void process_background_stop(void) { processes::stop_background(); }


namespace processes { namespace detail {
bool pinky_read(Record& r, char variable, uint32_t& value)
{
    if (r.native_step != pinky_native) {
        print(r, "Usa run pinky para leer datos interactivos");
        return false;
    }
    char message[] = "Ingresa a";
    message[8] = variable;
    print(r, message);
    r.input_started = pit_ticks();
    if (!tasks::block_native() || r.stop || r.native_closing) return false;
    value = r.input_value;
    return true;
}
} }

extern "C" uint32_t process_pinky_create(const char* file)
{
    char source[257];
    size_t size;
    if (ramfs_read(file, source, 256, &size) != RAMFS_OK) {
        console_line("ERROR: Pinky requiere un archivo de hasta 256 bytes");
        return 0;
    }
    uint32_t pid = processes::native_create("pinky", processes::pinky_native, nullptr);
    if (!pid) { console_line("ERROR: sin espacio para Pinky"); return 0; }
    auto* r = processes::detail::find(pid);
    r->program = processes::detail::Program::Pinky;
    memcpy(r->script, source, size);
    r->script[size] = 0;
    processes::detail::print_value(*r, "Pinky PID ", pid);
    return pid;
}

extern "C" int process_pinky_waiting(uint32_t pid)
{
    auto* r = processes::detail::find(pid);
    return r && r->native_step == processes::pinky_native &&
           r->threads[0].state == tasks::TaskState::Blocked;
}

extern "C" int process_pinky_input(uint32_t pid, const char* value)
{
    if (!process_pinky_waiting(pid)) return 0;
    uint32_t parsed;
    if (!processes::detail::parse_number(value, parsed, 999999u)) {
        console_line("Escribe un entero de 0 a 999999.");
        return 1;
    }
    auto* r = processes::detail::find(pid);
    r->input_value = parsed;
    r->input_wait += pit_ticks() - r->input_started;
    if (!tasks::wake_native(r->threads[0])) return 0;
    (void)processes::native_turn(pid);
    return process_pinky_waiting(pid);
}

extern "C" void process_pinky_cancel(uint32_t pid)
{
    if (process_pinky_waiting(pid)) (void)processes::terminate(pid);
}
