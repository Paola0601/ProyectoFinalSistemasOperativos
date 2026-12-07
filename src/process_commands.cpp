#include "process_internal.h"
extern "C" {
#include "console.h"
#include "desktop.h"
#include "shell.h"
#include "string.h"
}
namespace {
void number(uint32_t n)
{
    char data[10];size_t length=0;
    do {data[length++]='0'+n%10;n/=10;} while(n);
    while(length) console_putc(data[--length]);
}
void signed_number(int32_t n)
{
    if(n<0) {console_putc('-');number(static_cast<uint32_t>(-n));}
    else number(n);
}
void report(int result)
{
    using namespace processes;
    switch(result) {
    case OK:console_line("OK");break;
    case WAITING:console_line("Grupo pendiente: espera mensajes. Usa ipc send PID texto y start.");break;
    case INVALID:console_line("ERROR: argumentos invalidos");break;
    case NOT_FOUND:console_line("ERROR: programa, archivo o PID inexistente");break;
    case FULL:console_line("ERROR: tabla o buzon lleno");break;
    case NO_MEMORY:console_line("ERROR: memoria insuficiente; recursos recuperados");break;
    case BUSY:console_line("ERROR: grupo pendiente; termina o despierta sus procesos primero");break;
    case CLOSED:console_line("ERROR: proceso finalizado");break;
    case TOO_LONG:console_line("ERROR: argumento o mensaje demasiado largo");break;
    default:console_line("ERROR: ejecucion de programa");break;
    }
}
const char* token(const char* text,char* out,size_t capacity)
{
    while(*text==' '||*text=='\t') ++text;
    size_t length=0;
    while(*text && *text!=' ' && *text!='\t') {
        if(length+1>=capacity) return nullptr;
        out[length++]=*text++;
    }
    out[length]=0;
    while(*text==' '||*text=='\t') ++text;
    return text;
}
bool empty(const char* text)
{
    while(*text==' '||*text=='\t') ++text;
    return !*text;
}
bool pid_arg(const char* text,uint32_t& pid)
{
    char data[16];const char* rest=token(text,data,sizeof(data));
    return rest && !*rest && processes::detail::parse_number(data,pid,0x3FFFFFFEu) && pid;
}
void apps(const char* args)
{
    if(!empty(args)) {console_line("Uso: apps");return;}
    console_line("Programas propios del miniOS (comparten memoria del kernel):");
    console_line("echo texto | counter N | cpu N | threads N   (N: 1..20)");
    console_line("clock segundos (1..5) | receiver mensajes (1..4)");
    console_line("sender PID texto (max 47 bytes) | script archivo");
    console_line("start snake | start brick | start flap: abre un juego con PID.");
    console_line("spawn prepara procesos; start los ejecuta; top muestra actividad.");
}
void create(const char* args,bool immediately)
{
    char app[16],arguments[96];
    const char* rest=token(args,app,sizeof(app));
    if(!rest || !*app) {console_line("Uso: run|spawn programa [argumentos]");return;}
    size_t size=strlen(rest);
    while(size && (rest[size-1]==' '||rest[size-1]=='\t')) --size;
    if(size>=sizeof(arguments)) {report(processes::TOO_LONG);return;}
    memcpy(arguments,rest,size);arguments[size]=0;
    uint32_t pid=0;
    int result=processes::create(app,arguments,pid);
    if(result!=processes::OK) {report(result);return;}
    console_write("Proceso creado: PID ");number(pid);
    console_write(" programa ");console_line(app);
    if(immediately) report(processes::start(false));
}
void run(const char* args) {create(args,true);}
void spawn(const char* args) {create(args,false);}
void start(const char* args)
{
    if (desktop_game_name(args)) { desktop_start_game(args); return; }
    if(!empty(args)) {console_line("Uso: start [brick|snake|flap]");return;}
    report(processes::start(false));
}
void ps(const char* args)
{
    if(!empty(args)) {console_line("Uso: ps");return;}
    processes::print_table();
}
void htop(const char* args)
{
    if(!empty(args)) {console_line("Uso: htop");return;}
    console_line("PID PROGRAMA TIPO ESTADO TICKS TURNOS");
    for (size_t slot = 0; slot < PROCESS_SUMMARY_SLOTS; ++slot) {
        process_summary p;
        if (!process_summary_at(slot, &p)) continue;
        number(p.pid); console_putc(' '); console_write(p.name);
        console_write(p.game ? " juego-kernel " : p.background ? " fondo-kernel " :
                      p.application ? " app-kernel " : " hilo-kernel ");
        console_write(p.state); console_putc(' '); number(p.ticks);
        console_putc(' '); number(p.turns); console_putc('\n');
    }
}
void top(const char* args)
{
    if(!empty(args)) {console_line("Uso: top");return;}
    console_line("Monitor de procesos: se actualiza mientras ejecuta el grupo.");
    int result=processes::start(true);
    processes::print_table();
    report(result);
}
void kill(const char* args)
{
    uint32_t pid;
    if(!pid_arg(args,pid)) {console_line("Uso: kill PID");return;}
    int result=processes::terminate(pid);
    if(result!=processes::OK) {report(result);return;}
    processes::Info info;
    if(processes::inspect(pid,info)==processes::OK &&
       info.pcb.state!=tasks::ProcessState::Killed) (void)processes::start(false);
    console_line("Terminacion solicitada; consulta ps o wait PID.");
}
void wait_result(const char* args, bool in_window)
{
    uint32_t pid;
    if(!pid_arg(args,pid)) {console_line("Uso: wait PID");return;}
    processes::Info info;
    int result=processes::inspect(pid,info);
    if(result!=processes::OK) {report(result);return;}
    if(info.pcb.state!=tasks::ProcessState::Exited && info.pcb.state!=tasks::ProcessState::Killed) {
        if (in_window) { console_line("El proceso sigue activo. Consulta htop live."); return; }
        result=processes::start(false);
        if(result<0) {report(result);return;}
        (void)processes::inspect(pid,info);
    }
    if(info.pcb.state==tasks::ProcessState::Exited || info.pcb.state==tasks::ProcessState::Killed) {
        console_write("PID ");number(pid);console_write(" exit ");signed_number(info.pcb.exit_code);
        console_putc('\n');
    } else console_line("El proceso sigue bloqueado: necesita un mensaje o kill.");
}
void wait(const char* args) { wait_result(args, false); }
void ipc(const char* args)
{
    char operation[16],data[16];
    const char* rest=token(args,operation,sizeof(operation));
    const char* message=rest ? token(rest,data,sizeof(data)) : nullptr;
    uint32_t pid;
    if(!message || strcmp(operation,"send") || !*message ||
       !processes::detail::parse_number(data,pid,0x3FFFFFFEu) || !pid) {
        console_line("Uso: ipc send PID texto");return;
    }
    report(processes::send(pid,message));
}
}
extern "C" void process_background_run(const char* args)
{
    char program[16], n[8];
    const char* rest = token(args, program, sizeof(program));
    const char* end = rest ? token(rest, n, sizeof(n)) : nullptr;
    uint32_t steps;
    if (!end || *end || strcmp(program, "counter") ||
        !processes::detail::parse_number(n, steps, 20) || !steps) {
        console_line("Uso en TERM: run counter N (1..20)");
        return;
    }
    uint32_t pid = processes::create_counter_background(steps);
    if (!pid) { console_line("ERROR: sin espacio para otro proceso"); return; }
    console_write("Contador en segundo plano, PID ");
    number(pid); console_putc('\n');
}

extern "C" void process_window_kill(const char* args)
{
    uint32_t pid;
    if (!pid_arg(args, pid)) { console_line("Uso: kill PID"); return; }
    int result = processes::terminate_from_window(pid);
    if (result == processes::NOT_FOUND) { console_line("ERROR: PID inexistente"); return; }
    if (result == processes::BUSY) { console_line("ERROR: el grupo requiere la Consola"); return; }
    report(result);
}

extern "C" void process_window_wait(const char* args) { wait_result(args, true); }

extern "C" int process_commands_init(void)
{
    static const shell_command commands[]={
        {"apps","lista programas integrados y scripts",apps},
        {"run","crea un proceso y ejecuta el grupo: run programa argumentos",run},
        {"spawn","prepara un proceso: spawn programa argumentos",spawn},
        {"start","ejecuta procesos preparados o despertados",start},
        {"ps","muestra PCB, estados, hilos y estadisticas",ps},
        {"htop","consulta los procesos sin iniciar otro grupo",htop},
        {"top","ejecuta el grupo con monitor periodico",top},
        {"kill","solicita terminar un proceso: kill PID",kill},
        {"wait","ejecuta el grupo y consulta salida: wait PID",wait},
        {"ipc","envia un mensaje: ipc send PID texto",ipc},
    };
    for(const auto& command:commands) {
        int result=shell_register_command(&command);
        if(result!=SHELL_REGISTER_OK) return result;
    }
    return SHELL_REGISTER_OK;
}
