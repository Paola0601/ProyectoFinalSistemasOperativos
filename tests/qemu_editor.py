"""Prueba del editor por lineas con teclado PS/2 real en QEMU."""
import argparse, json, pathlib, re, socket, subprocess, tempfile, time
from qemu_scheduler import wait_for

def main(qemu,iso,memory="128M"):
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
                    def command(text, end=prompt):
                        start=serial.stat().st_size
                        mapping={" ":"spc","\n":"ret","\t":"tab",";":"semicolon","\b":"backspace",
                                 ".":"dot","-":"minus","/":"slash","_":"shift-minus"}
                        for char in text+"\n":
                            key=mapping.get(char,char)
                            if char.isupper():key="shift-"+char.lower()
                            assert hmp("sendkey "+key+" 10").strip()==""
                            time.sleep(.018)
                        wait_for(lambda:serial.stat().st_size>start and serial.read_bytes().endswith(end))
                        response=serial.read_bytes()[start:].decode(errors="replace")
                        assert "EXCEPTION" not in response,response
                        steps.append(text)
                        return response
                    edit=b"edit> "
                    assert "edit - " in command("help")
                    assert "Uso:" in command("edit")
                    assert "Uso:" in command("edit a b")
                    assert "invalido" in command("edit ../malo")
                    command("edit saludo",edit)
                    for line in ["print hola","sleep 2","print adios","exit 7"]:
                        command(line,edit)
                    assert "archivo guardado" in command(".save")
                    output=command("cat saludo")
                    assert "print hola\nsleep 2\nprint adios\nexit 7\n" in output,output
                    output=command("run script saludo")
                    assert "] hola\n" in output and "] adios\n" in output,output
                    pid=int(re.search(r"PID (\d+)",output)[1])
                    assert f"PID {pid} exit 7" in command(f"wait {pid}")
                    command("edit saludo",edit)
                    command(".clear",edit)
                    command("cambio",edit)
                    assert "sin cambios" in command(".cancel")
                    assert "print hola\nsleep 2\nprint adios\nexit 7\n" in command("cat saludo")
                    command("edit nuevo",edit)
                    command("sin guardar",edit)
                    command(".cancel")
                    assert "archivo no encontrado" in command("cat nuevo")
                    command("edit nota",edit)
                    command("holx\b a",edit)
                    command("segunda",edit)
                    command(".undo",edit)
                    output=command(".show",edit)
                    assert "hol a\n" in output and "segunda" not in output,output
                    command("..save",edit)
                    command(".save")
                    assert "hol a\n.save\n" in command("cat nota")
                    command("edit nota",edit)
                    command(".clear",edit)
                    command("x"*255,edit)
                    assert "linea descartada" in command("y",edit)
                    assert "demasiado larga" in command("z"*257,edit)
                    command(".save")
                    assert "x"*255+"\n" in command("cat nota")
                    command("edit nota",edit)
                    command(".undo",edit)
                    command(".save")
                    output=command("cat nota")
                    assert "x"*20 not in output,output
                    assert "OK" in command("write nota anterior")
                    command("edit nota",edit)
                    command("nueva",edit)
                    command(".save")
                    assert "anterior\nnueva\n" in command("cat nota")
                    for i in range(14):
                        assert "OK" in command(f"touch f{i}")
                    command("edit extra",edit)
                    command("contenido",edit)
                    assert "borrador conservado" in command(".save",edit)
                    assert "contenido\n" in command(".show",edit)
                    command(".cancel")
                    assert "archivo no encontrado" in command("cat extra")
                    command("edit nota",edit)
                    command(".clear",edit)
                    command("aun funciona",edit)
                    command(".save")
                    assert "aun funciona\n" in command("cat nota")
                    qmp("quit")
            assert guest.wait(timeout=5)==0
        finally:
            if guest.poll() is None:guest.terminate()
            try:guest.communicate(timeout=3)
            except subprocess.TimeoutExpired:guest.kill();guest.communicate()
            (results/"editor-serial.log").write_bytes(serial.read_bytes())
            (results/"editor-commands.json").write_text(json.dumps(steps,indent=2))
    print(f"PASS editor: {len(steps)} entradas; scripts, cancelacion, limites, deshacer y almacen lleno")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("qemu");p.add_argument("iso",type=pathlib.Path)
    a=p.parse_args()
    main(a.qemu,a.iso.resolve())
