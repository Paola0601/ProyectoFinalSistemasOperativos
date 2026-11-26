#include "process_internal.h"
extern "C" {
#include "string.h"
#include "ramfs.h"
#include "pit.h"
#include "irq.h"
}
namespace processes { namespace detail {
bool parse_number(const char* text,uint32_t& value,uint32_t maximum)
{
    if(!text || !*text) return false;
    value=0;
    for(size_t i=0;text[i];i++) {
        if(text[i]<'0'||text[i]>'9') return false;
        uint32_t digit=text[i]-'0';
        if(digit>maximum || value>(maximum-digit)/10) return false;
        value=value*10+digit;
    }
    return true;
}
static const char* split(const char* text,char* token,size_t capacity)
{
    while(*text==' '||*text=='\t') ++text;
    size_t n=0;
    while(*text && *text!=' ' && *text!='\t') {
        if(n+1>=capacity) return nullptr;
        token[n++]=*text++;
    }
    token[n]=0;
    while(*text==' '||*text=='\t') ++text;
    return text;
}
int prepare_program(Record& r,const char* name,const char* args)
{
    if(strlen(name)>=sizeof(r.name) || strlen(args)>=sizeof(r.arguments)) return TOO_LONG;
    Program program;
    if(strcmp(name,"echo")==0) program=Program::Echo;
    else if(strcmp(name,"counter")==0) program=Program::Counter;
    else if(strcmp(name,"clock")==0) program=Program::Clock;
    else if(strcmp(name,"cpu")==0) program=Program::Cpu;
    else if(strcmp(name,"threads")==0) program=Program::Threads;
    else if(strcmp(name,"sender")==0) program=Program::Sender;
    else if(strcmp(name,"receiver")==0) program=Program::Receiver;
    else if(strcmp(name,"script")==0) program=Program::Script;
    else return NOT_FOUND;
    uint32_t amount=1;
    if(program==Program::Counter || program==Program::Cpu || program==Program::Threads ||
       program==Program::Clock || program==Program::Receiver) {
        uint32_t limit=program==Program::Clock ? 5 : program==Program::Receiver ? 4 : 20;
        if(!parse_number(args,amount,limit) || !amount) return INVALID;
    }
    if(program==Program::Sender) {
        char pid[16];const char* message=split(args,pid,sizeof(pid));
        if(!message || !*message || !parse_number(pid,amount,0x3FFFFFFEu) || !amount) return INVALID;
        if(strlen(message)>=message_size) return TOO_LONG;
    }
    char source[257]{};
    if(program==Program::Script) {
        size_t size=0;
        int result=ramfs_read(args,source,256,&size);
        if(result!=RAMFS_OK) return result==RAMFS_NOT_FOUND ? NOT_FOUND : INVALID;
        source[size]=0;
    }
    // No alterar el slot reutilizable hasta haber validado todo.
    r.program=program;r.amount=amount;
    memcpy(r.name,name,strlen(name)+1);
    memcpy(r.arguments,args,strlen(args)+1);
    memcpy(r.script,source,sizeof(source));
    return OK;
}
static bool receive_and_print(Record& r)
{
    Message message;
    if(receive(message)!=OK) return false;
    print_value(r,"mensaje de PID ",message.sender);
    print(r,message.text);
    return true;
}
static void script(Record& r)
{
    size_t position=0,instructions=0;
    while(r.script[position] && !r.stop) {
        if(++instructions>16) {r.pcb.exit_code=PROGRAM_ERROR;return;}
        char line[257];size_t n=0;
        while(r.script[position] && r.script[position]!=';' && r.script[position]!='\n')
            line[n++]=r.script[position++];
        if(r.script[position]) ++position;
        while(n && (line[n-1]==' '||line[n-1]=='\t')) --n;
        line[n]=0;
        char operation[16];const char* args=split(line,operation,sizeof(operation));
        if(!args) {r.pcb.exit_code=PROGRAM_ERROR;return;}
        if(!*operation) continue;
        uint32_t value=0;
        if(strcmp(operation,"print")==0) print(r,args);
        else if(strcmp(operation,"sleep")==0 && parse_number(args,value,500) && value) {
            if(!pause(r,value)) return;
        } else if(strcmp(operation,"send")==0) {
            char pid[16];const char* text=split(args,pid,sizeof(pid));
            if(!text || !parse_number(pid,value,0x3FFFFFFEu) || send(value,text)!=OK) {
                r.pcb.exit_code=PROGRAM_ERROR;return;
            }
        } else if(strcmp(operation,"recv")==0 && !*args) {
            if(!receive_and_print(r) && !r.stop) r.pcb.exit_code=PROGRAM_ERROR;
        } else if(strcmp(operation,"exit")==0 && parse_number(args,value,255)) {
            r.pcb.exit_code=value;return;
        } else {r.pcb.exit_code=PROGRAM_ERROR;return;}
    }
}
void execute(Record& r)
{
    if(r.program==Program::Echo) {print(r,r.arguments);return;}
    if(r.program==Program::Script) {script(r);return;}
    if(r.program==Program::Sender) {
        char pid[16];const char* text=split(r.arguments,pid,sizeof(pid));
        int result=text ? send(r.amount,text) : INVALID;
        r.pcb.exit_code=result==OK ? 0 : result;
        if(result==OK) print_value(r,"mensaje enviado a PID ",r.amount);
        return;
    }
    if(r.program==Program::Receiver) {
        for(uint32_t i=0;i<r.amount && !r.stop;i++) {
            if(!receive_and_print(r)) {if(!r.stop) r.pcb.exit_code=PROGRAM_ERROR;return;}
        }
        return;
    }
    volatile uint32_t* value=reinterpret_cast<volatile uint32_t*>(r.pcb.data_frame);
    for(uint32_t i=0;i<r.amount && !r.stop;i++) {
        if(r.program==Program::Clock) {
            if(!pause(r,100)) return;
            ++*value;
            print_value(r,"reloj segundos ",*value);
            continue;
        }
        if(r.program==Program::Threads) {
            if(!r.gate.wait()) {r.pcb.exit_code=PROGRAM_ERROR;return;}
            ++*value;
            if(!r.gate.signal()) {r.pcb.exit_code=PROGRAM_ERROR;return;}
        } else ++*value;
        print_value(r,"avance ",*value);
        if(r.program==Program::Cpu) {
            const uint32_t start=pit_ticks();
            while(pit_ticks()-start<3) __asm__ volatile("" ::: "memory");
        } else if(!pause(r,2)) return;
    }
    if(!r.stop) print_value(r,"resultado ",*value);
}
} }
