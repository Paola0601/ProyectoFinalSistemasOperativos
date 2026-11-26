#ifndef MINIOS_PROCESS_H
#define MINIOS_PROCESS_H
#include "types.h"
#ifdef __cplusplus
#include "tasks.h"
namespace processes {
constexpr size_t capacity = 6;
constexpr size_t message_capacity = 4;
constexpr size_t message_size = 48;
enum Result {
    OK=0, WAITING=1, INVALID=-1, NOT_FOUND=-2, FULL=-3,
    NO_MEMORY=-4, BUSY=-5, CLOSED=-6, TOO_LONG=-7, PROGRAM_ERROR=-8
};
struct Message { uint32_t sender; char text[message_size]; };
struct Info {
    tasks::PCB pcb;
    uint32_t cpu_ticks;
    uint32_t dispatches;
    uint32_t progress;
};
int create(const char* program, const char* arguments, uint32_t& pid);
int start(bool monitor);
int terminate(uint32_t pid);
int inspect(uint32_t pid, Info& info);
int send(uint32_t pid, const char* text);
int receive(Message& message);
uint32_t current_pid();
void print_table();
const char* state_name(tasks::ProcessState state);
}
extern "C" {
#endif
int process_commands_init(void);
#ifdef __cplusplus
}
#endif
#endif
