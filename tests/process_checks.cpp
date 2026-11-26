#include "process.h"
extern "C" {
#include "frames.h"
#include "serial.h"
#include "pit.h"
}
namespace {
#define CHECK(x) do { if(!(x)) {serial_write("FAIL procesos: " #x "\n");return false;} } while(0)
class FrameChain {
    uint32_t head=0;
public:
    ~FrameChain() {while(head) release_one();}
    uint32_t take_all() {
        uint32_t count=0;
        while(uint32_t frame=frames_alloc()) {
            *reinterpret_cast<uint32_t*>(frame)=head;
            head=frame;++count;
        }
        return count;
    }
    bool release_one() {
        if(!head) return false;
        uint32_t frame=head;
        head=*reinterpret_cast<uint32_t*>(frame);
        return frames_free(frame)!=0;
    }
};
bool exhaustion()
{
    using namespace processes;
    FrameChain chain;
    CHECK(chain.take_all()>3);
    uint32_t pid=0;
    CHECK(create("echo","sin memoria",pid)==NO_MEMORY);
    CHECK(chain.release_one());
    CHECK(create("echo","sin pila",pid)==OK);
    Info info;
    CHECK(inspect(pid,info)==OK && info.pcb.data_frame!=0);
    CHECK(start(false)==NO_MEMORY);
    CHECK(inspect(pid,info)==OK && info.pcb.data_frame==0 &&
          info.pcb.state==tasks::ProcessState::Exited);
    uint32_t recovered=frames_alloc();
    CHECK(recovered!=0 && frames_alloc()==0);
    CHECK(frames_free(recovered));
    // Dos frames libres: datos + primera pila; la segunda pila debe fallar.
    CHECK(chain.release_one());
    CHECK(create("threads","2",pid)==OK);
    CHECK(start(false)==NO_MEMORY);
    CHECK(inspect(pid,info)==OK && info.pcb.data_frame==0);
    uint32_t a=frames_alloc(),b=frames_alloc();
    CHECK(a && b && a!=b && frames_alloc()==0);
    CHECK(frames_free(a) && frames_free(b));
    return true;
}
bool messages_and_busy()
{
    using namespace processes;
    uint32_t pid=0,other=0;
    Message message;
    CHECK(create(nullptr,"",other)==INVALID && create("echo",nullptr,other)==INVALID);
    CHECK(send(1,nullptr)==INVALID);
    CHECK(receive(message)==INVALID && current_pid()==0);
    CHECK(create("receiver","4",pid)==OK);
    CHECK(send(pid,"uno")==OK && send(pid,"dos")==OK &&
          send(pid,"tres")==OK && send(pid,"cuatro")==OK);
    CHECK(send(pid,"quinto")==FULL);
    Info info;
    CHECK(inspect(pid,info)==OK && info.pcb.messages==4);
    CHECK(terminate(pid)==OK);
    CHECK(inspect(pid,info)==OK && info.pcb.state==tasks::ProcessState::Killed &&
          info.pcb.data_frame==0 && info.pcb.messages==0);
    CHECK(send(pid,"tarde")==CLOSED);
    CHECK(create("receiver","1",pid)==OK);
    CHECK(start(false)==WAITING);
    CHECK(create("echo","no pisar grupo",other)==BUSY);
    CHECK(inspect(pid,info)==OK && info.pcb.state==tasks::ProcessState::Blocked);
    CHECK(terminate(pid)==OK && start(false)==OK);
    CHECK(inspect(pid,info)==OK && info.pcb.state==tasks::ProcessState::Killed &&
          info.pcb.data_frame==0 && info.pcb.exit_code==-9);
    CHECK(create("threads","3",pid)==OK && start(false)==OK);
    CHECK(inspect(pid,info)==OK && info.progress==6 && info.pcb.data_frame==0);
    const uint32_t finished=info.pcb.finished_tick;
    const uint32_t start_tick=pit_ticks();
    while(pit_ticks()-start_tick<2) __asm__ volatile("" ::: "memory");
    CHECK(inspect(pid,info)==OK && info.progress==6 && info.pcb.finished_tick==finished);
    return true;
}
}
extern "C" void process_selftest(void)
{
    bool passed=exhaustion() && messages_and_busy();
    serial_write(passed ? "PASS procesos: errores y recuperacion de recursos\n"
                        : "FAIL procesos: errores y recuperacion de recursos\n");
}
