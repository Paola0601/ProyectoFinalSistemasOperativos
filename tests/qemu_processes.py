"""Pruebas de procesos administrados, programas propios e IPC en QEMU."""
import argparse, json, pathlib, re, socket, subprocess, tempfile, time
from qemu_scheduler import wait_for

def main(qemu,iso,memory="128M",check_process=False):
    results=iso.parent/"test-results"
    results.mkdir(parents=True,exist_ok=True)
    steps=[]
    with tempfile.TemporaryDirectory(prefix="minios-processes-") as tmp:
        folder=pathlib.Path(tmp);serial=folder/"serial.log";endpoint=folder/"qmp"
        serial.touch()
        guest=subprocess.Popen([qemu,"-accel","tcg","-cdrom",str(iso),"-m",memory,
            "-display","none","-serial",f"file:{serial}",
            "-qmp",f"unix:{endpoint},server=on,wait=off","-no-reboot"],
            stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
        try:
            wait_for(endpoint.exists)
            with socket.socket(socket.AF_UNIX) as connection:
                connection.settimeout(10);connection.connect(str(endpoint))
                with connection.makefile("rwb",buffering=0) as wire:
                    assert "QMP" in json.loads(wire.readline())
                    def qmp(name,args=None):
                        wire.write((json.dumps({"execute":name,"arguments":args or {}})+"\n").encode())
                        while True:
                            reply=json.loads(wire.readline())
                            assert "error" not in reply,reply
                            if "return" in reply:return reply["return"]
                    def hmp(command):
                        return qmp("human-monitor-command",{"command-line":command})
                    qmp("qmp_capabilities")
                    prompt=b"miniOS> "
                    wait_for(lambda:serial.read_bytes().endswith(prompt))
                    boot=serial.read_text(errors="replace")
                    assert "ERROR:" not in boot and "EXCEPTION" not in boot,boot
                    if check_process:assert "PASS procesos: errores y recuperacion de recursos" in boot,boot
                    def command(text):
                        start=serial.stat().st_size
                        mapping={" ":"spc","\n":"ret","\t":"tab",";":"semicolon",
                                 ".":"dot","-":"minus","/":"slash","_":"shift-minus"}
                        for char in text+"\n":
                            key=mapping.get(char,char)
                            if char.isupper():key="shift-"+char.lower()
                            assert hmp("sendkey "+key+" 10").strip()==""
                            time.sleep(.018)
                        wait_for(lambda:serial.stat().st_size>start and serial.read_bytes().endswith(prompt))
                        response=serial.read_bytes()[start:].decode(errors="replace")
                        assert "EXCEPTION" not in response,response
                        steps.append(text)
                        return response
                    def frame_counts():
                        response=command("framesinfo")
                        match=re.search(r"Total asignables: (0x[0-9A-F]+)\nLibres: (0x[0-9A-F]+)\nOcupados: (0x[0-9A-F]+)",response)
                        assert match,response
                        return tuple(int(x,16) for x in match.groups())
                    def spawn(app):
                        response=command("spawn "+app)
                        match=re.search(r"Proceso creado: PID (\d+)",response)
                        assert match,response
                        return int(match[1])
                    def row(pid,state,program=None):
                        text=command("ps")
                        match=re.search(rf"^{pid} 0 (\w+) {state} (\d+) (\d+) (\d+) (\d+) (-?\d+)$",text,re.M)
                        assert match,text
                        if program:assert match[1]==program,text
                        return match
                    initial=frame_counts()
                    paging=command("paginginfo")
                    tables=re.search(r"Tablas activas: (0x[0-9A-F]+)",paging)
                    assert tables,paging
                    assert initial[2]==int(tables[1],16)+1, "Recursos de procesos retenidos al arrancar"
                    helptext=command("help")
                    for name in ["apps","run","spawn","start","ps","top","kill","wait","ipc"]:
                        assert "  "+name+" - " in helptext,helptext
                    assert "Programas propios" in command("apps")
                    pid=spawn("echo hola")
                    assert row(pid,"Ready")[2]=="1"
                    assert frame_counts()[1]==initial[1]-1
                    assert f"[{pid}] hola\n" in command("start")
                    row(pid,"Exited","echo")
                    assert f"PID {pid} exit 0" in command(f"wait {pid}")
                    assert "proceso finalizado" in command(f"ipc send {pid} tarde")
                    assert frame_counts()==initial

                    response=command("run threads 3")
                    pid=int(re.search(r"PID (\d+)",response)[1])
                    assert f"[{pid}] resultado 6" in response,response
                    assert row(pid,"Exited","threads")[2]=="2"
                    assert frame_counts()==initial

                    cpu=spawn("cpu 5");clock=spawn("clock 1")
                    response=command("top")
                    assert "reloj segundos 1" in response and "ESTADO HILOS TICKS" in response,response
                    assert int(row(cpu,"Exited","cpu")[3])>0
                    row(clock,"Exited","clock")
                    assert frame_counts()==initial

                    receiver=spawn("receiver 2")
                    assert "Grupo pendiente" in command("start")
                    row(receiver,"Blocked")
                    assert frame_counts()[1]==initial[1]-2
                    assert "grupo pendiente" in command("spawn echo no")
                    assert "OK" in command(f"ipc send {receiver} uno")
                    response=command("start")
                    assert f"[{receiver}] uno" in response and "Grupo pendiente" in response,response
                    row(receiver,"Blocked")
                    assert "OK" in command(f"ipc send {receiver} dos")
                    response=command("start")
                    assert f"[{receiver}] dos" in response,response
                    row(receiver,"Exited")
                    assert frame_counts()==initial

                    receiver=spawn("receiver 1")
                    assert "Grupo pendiente" in command("top")
                    row(receiver,"Blocked")
                    assert "Terminacion solicitada" in command(f"kill {receiver}")
                    row(receiver,"Killed")
                    assert f"PID {receiver} exit -9" in command(f"wait {receiver}")
                    assert frame_counts()==initial

                    receiver=spawn("receiver 4")
                    for text in ["a","b","c","d"]:assert "OK" in command(f"ipc send {receiver} {text}")
                    assert "buzon lleno" in command(f"ipc send {receiver} quinto")
                    assert row(receiver,"Ready")[5]=="4"
                    response=command("start")
                    positions=[response.index(f"[{receiver}] {text}\n") for text in ["a","b","c","d"]]
                    assert positions==sorted(positions),response
                    assert frame_counts()==initial

                    receiver=spawn("receiver 1")
                    sender=spawn(f"sender {receiver} hola")
                    response=command("start")
                    assert f"[{receiver}] mensaje de PID {sender}" in response,response
                    assert f"[{receiver}] hola" in response,response
                    row(receiver,"Exited");row(sender,"Exited")
                    assert frame_counts()==initial

                    assert "OK" in command("touch programa")
                    assert "OK" in command("write programa print hola;sleep 2;print adios;exit 7")
                    script_pid=spawn("script programa")
                    assert "OK" in command("write programa print cambiado")
                    response=command("start")
                    assert f"[{script_pid}] hola" in response and f"[{script_pid}] adios" in response,response
                    assert f"[{script_pid}] cambiado" not in response
                    assert f"PID {script_pid} exit 7" in command(f"wait {script_pid}")
                    assert "OK" in command("write programa operacioninvalida")
                    response=command("run script programa")
                    bad_pid=int(re.search(r"PID (\d+)",response)[1])
                    assert f"PID {bad_pid} exit -8" in command(f"wait {bad_pid}")
                    assert frame_counts()==initial

                    receiver=spawn("receiver 1")
                    assert "demasiado largo" in command(f"ipc send {receiver} "+"x"*48)
                    assert row(receiver,"Ready")[5]=="0"
                    assert "OK" in command(f"ipc send {receiver} "+"x"*47)
                    assert "x"*47 in command("start")
                    assert frame_counts()==initial
                    for request in ["run inexistente","run clock 0","run cpu 21","kill abc","wait 99999","ipc send 99999 hola"]:
                        response=command(request)
                        assert "ERROR:" in response or "Uso:" in response,response
                    assert frame_counts()==initial

                    pids=[spawn("echo cola") for _ in range(6)]
                    assert "tabla o buzon lleno" in command("spawn echo extra")
                    assert frame_counts()[1]==initial[1]-6
                    for pid in pids:
                        assert "Terminacion solicitada" in command(f"kill {pid}")
                        row(pid,"Killed")
                    assert frame_counts()==initial
                    assert "OK" in command("start")
                    response=command("run echo reutilizado")
                    assert "reutilizado\n" in response and "Proceso creado: PID" in response
                    assert frame_counts()==initial

                    assert "PASS racetest protected" in command("racetest protected")
                    assert "PASS deadlocktest safe" in command("deadlocktest safe")
                    assert "PASS scheduler" in command("schedtest")
                    assert "PASS blocktest" in command("blocktest")
                    assert frame_counts()==initial
                    registers=hmp("info registers")
                    assert int(re.search(r"EFL=(\w+)",registers)[1],16)&0x200
                    assert int(re.search(r"CR0=(\w+)",registers)[1],16)&0x80000000
                    qmp("quit")
            assert guest.wait(timeout=5)==0
        finally:
            if guest.poll() is None:guest.terminate()
            try:guest.communicate(timeout=3)
            except subprocess.TimeoutExpired:guest.kill();guest.communicate()
            (results/f"processes-{memory}-serial.log").write_bytes(serial.read_bytes())
            (results/f"processes-{memory}-commands.json").write_text(json.dumps(steps,indent=2))
    print(f"PASS procesos/IPC: {len(steps)} comandos; programas, PCB, hilos, mensajes, scripts, monitor y recursos")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("qemu");p.add_argument("iso",type=pathlib.Path)
    p.add_argument("memory",nargs="?",default="128M")
    p.add_argument("--check-process",action="store_true")
    a=p.parse_args()
    main(a.qemu,a.iso.resolve(),a.memory,a.check_process)
