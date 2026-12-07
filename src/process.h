#ifndef MINIOS_PROCESS_H
#define MINIOS_PROCESS_H
#include "types.h"
#define PROCESS_COMMAND_SLOTS 6
#define PROCESS_APP_SLOTS 3
#define PROCESS_SUMMARY_SLOTS (PROCESS_COMMAND_SLOTS + PROCESS_APP_SLOTS)
#ifdef __cplusplus
#include "tasks.h"
namespace processes {
constexpr size_t capacity = PROCESS_COMMAND_SLOTS;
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
int terminate_from_window(uint32_t pid);
uint32_t create_counter_background(uint32_t count);
int inspect(uint32_t pid, Info& info);
int send(uint32_t pid, const char* text);
int receive(Message& message);
uint32_t current_pid();
void print_table();
const char* state_name(tasks::ProcessState state);
}
extern "C" {
#endif
struct process_summary {
    uint32_t pid, ticks, turns, ppid, threads, elapsed, input_wait, ram_kib;
    const char* name;
    int game, background, application;
    const char* state;
};
int process_summary_at(size_t slot, struct process_summary* out);
/* Procesos internos que ceden despues de cada actualizacion del escritorio. */
uint32_t process_native_create(const char* name, void (*step)(void*), void* context, int application);
int process_native_turn(uint32_t pid);
int process_native_alive(uint32_t pid);
void process_native_close(uint32_t pid);
void process_background_run(const char* args);
void process_window_kill(const char* args);
void process_window_wait(const char* args);
uint32_t process_pinky_create(const char* file);
int process_pinky_waiting(uint32_t pid);
int process_pinky_input(uint32_t pid, const char* value);
void process_pinky_cancel(uint32_t pid);
void process_background_step(void);
void process_background_stop(void);
int process_commands_init(void);
#ifdef __cplusplus
}
#endif
#endif
