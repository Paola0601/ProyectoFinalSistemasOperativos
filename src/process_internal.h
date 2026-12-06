#ifndef MINIOS_PROCESS_INTERNAL_H
#define MINIOS_PROCESS_INTERNAL_H
#include "process.h"
#include "scheduler.h"
#include "semaphore.h"
namespace processes { namespace detail {
enum class Program { Echo, Counter, Clock, Cpu, Threads, Sender, Receiver, Script, Pinky };
enum class Wait { None, Timer, Message };
struct Record {
    tasks::PCB pcb{};
    tasks::TCB threads[2];
    void (*native_step)(void*) = nullptr;
    void* native_context = nullptr;
    bool native_closing = false;
    bool native_app = false;
    bool used = false;
    bool admitted = false;
    bool stop = false;
    bool finished_recorded = false;
    uint32_t last_progress = 0;
    uint32_t next_turn = 0;
    uint32_t input_started = 0, input_wait = 0, input_value = 0;
    uint32_t cpu_ticks = 0;
    uint32_t dispatches = 0;
    uint32_t amount = 1;
    Program program = Program::Echo;
    char name[16]{};
    char arguments[96]{};
    char script[257]{};
    Message inbox[message_capacity]{};
    size_t head = 0;
    size_t count = 0;
    scheduler::WaitQueue readers;
    Wait waiting[2]{};
    synchronization::Semaphore gate{1};
};
extern Record records[PROCESS_SUMMARY_SLOTS];
extern bool running;
extern bool group_open;
Record* find(uint32_t pid);
Record* current();
void refresh(Record& record);
void print(Record& record, const char* text);
void print_value(Record& record, const char* label, uint32_t value);
bool pause(Record& record, uint32_t ticks);
bool parse_number(const char* text, uint32_t& value, uint32_t maximum);
void execute(Record& record);
bool pinky_read(Record& record, char variable, uint32_t& value);
void entry();
int prepare_program(Record& record, const char* program, const char* arguments);
} }
#endif
