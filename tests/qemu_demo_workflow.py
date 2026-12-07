"""Ensayo de TERM, juegos por PID y la nota de comandos con un disco descartable."""
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from threading import Thread

from qemu_desktop import BLUE, GRAY, pixel, run_guest, wait_for
from qemu_net import NET_USER
from qemu_pinky_interactivo import INK, check_deadlock_panel, source, terminal_contains
from qemu_session import command
from qemu_unificada import terminal_output
from qemu_web import loaded, page, scan, test_server

ROOT = Path(__file__).resolve().parents[1]


def desktop(vm):
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True


def max_term(vm):
    vm.click(335, 33)
    vm.click(483, 296)


def visible(vm, text):
    wait_for(lambda: terminal_output(vm, text))


def files_and_help(vm):
    desktop(vm)
    max_term(vm)
    vm.type("help\n")
    visible(vm, "informacion del sistema")
    vm.key("pgup")
    visible(vm, "Comandos de la ventana")
    vm.key("end")
    vm.type("clear\nhelp procesos\n")
    visible(vm, "htop live actualiza")
    vm.type("clear\nmkdir prueba\ncd prueba\npwd\nls\n")
    visible(vm, "Carpeta vacia")
    visible(vm, "prueba")
    vm.type("touch pao.txt\nwrite pao.txt me gustan los gatos\ncat pao.txt\n")
    visible(vm, "me gustan los gatos")
    vm.type("append pao.txt . Tambien me gustan los perros\ncat pao.txt\n")
    visible(vm, "gatos? Tambien me gustan los perros")
    vm.type("cp pao.txt /copia.txt\nmv /copia.txt copia.txt\n")
    vm.type("cd /ausente\n")
    visible(vm, "carpeta no encontrada")
    vm.type("cd ..\nls\n")
    visible(vm, "prueba")
    vm.click(604, 20)
    vm.click(285, 33)
    wait_for(lambda: scan(vm.capture(), 48, 176, 8, INK).startswith("COMANDOS"))
    vm.click(53, 190)  # Cuarta entrada de la raíz: prueba.
    vm.key("ret")
    wait_for(lambda: scan(vm.capture(), 48, 156, 7, INK) == "pao?txt")
    vm.capture("demo-archivos-ruta")
    vm.click(52, 460)
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat /prueba/copia.txt", b"me gustan los gatos. Tambien me gustan los perros")
    command(vm, "ls /", b"prueba/\n")
    command(vm, "ls /prueba", b"pao.txt")
    command(vm, "mkdir ensayo", b"OK")
    command(vm, "cd ensayo", b"miniOS> ")
    command(vm, "pwd", b"/ensayo")
    command(vm, "ls", b"Carpeta vacia: /ensayo")
    command(vm, "touch nota.txt", b"OK")
    command(vm, "write nota.txt hola", b"OK")
    command(vm, "append nota.txt . Adios", b"OK")
    command(vm, "cat nota.txt", b"hola. Adios")
    command(vm, "cd ..", b"miniOS> ")
    command(vm, "syncfs", b"archivos guardados")


def processes(vm):
    desktop(vm)
    vm.click(335, 33)
    vm.type("touch comparar.pky\n")
    source(vm)
    vm.type("run pinky comparar.pky\n")
    wait_for(lambda: terminal_contains(vm, 320, "Ingresa a"))
    vm.click(435, 33)
    vm.type("htop live\n")

    def compact(x, count):
        return scan(vm.capture(), x, 359, count, INK).strip()

    wait_for(lambda: compact(143, 8) == "Blocked")
    pinky = int(compact(34, 4))
    vm.key("q")
    vm.type(f"kill {pinky}\n")
    wait_for(lambda: terminal_contains(vm, 34, "OK"))
    vm.type("htop live\n")
    wait_for(lambda: compact(143, 8) == "Killed")
    assert int(compact(34, 4)) == pinky
    check_deadlock_panel(vm)
    vm.click(497, 296)  # Cierra TERM 1.
    vm.click(135, 33)
    vm.click(185, 33)
    vm.click(64, 296)   # TERM 2, que conservó htop.
    vm.click(197, 296)  # Maximiza TERM 2.

    def live_pid(name, state):
        frame = vm.capture()
        for y in range(96, 210, 12):
            if scan(frame, 82, y, 8, INK).strip() == name and scan(frame, 184, y, 8, INK).strip() == state:
                return int(scan(frame, 18, y, 4, INK).strip())
        return 0

    snake = wait_for(lambda: live_pid("snake", "Ready"))
    brick = wait_for(lambda: live_pid("brick", "Ready"))
    vm.key("q")
    vm.type(f"kill {snake}\n")
    visible(vm, "OK")
    vm.type(f"wait {snake}\n")
    visible(vm, f"PID {snake} exit")
    vm.type(f"kill {snake}\n")
    visible(vm, "proceso finalizado")
    vm.type("kill 999999\n")
    visible(vm, "PID inexistente")
    vm.type("htop live\n")
    wait_for(lambda: live_pid("snake", "Killed") == snake)
    assert live_pid("brick", "Ready") == brick
    vm.capture("demo-snake-killed")
    vm.click(604, 20)  # Restaura TERM 2.
    frame = vm.capture("demo-brick-sigue")
    assert pixel(frame, 368, 102) not in (BLUE, GRAY), "SNAKE sigue en pantalla"
    assert pixel(frame, 114, 184) in (BLUE, GRAY), "BRICK se cerro"


def clipboard(vm):
    desktop(vm)
    vm.click(155, 75)
    wait_for(lambda: pixel(vm.capture(), 216, 172) == BLUE)
    vm.key("home")
    vm.key("shift-end")
    vm.key("ctrl-c")
    time.sleep(0.15)  # Deja que el editor procese la copia antes de cambiar el foco.
    max_term(vm)
    vm.key("ctrl-shift-v")
    vm.key("ret")
    visible(vm, "copia un archivo")
    vm.click(617, 20)  # Cierra TERM maximizada.
    wait_for(lambda: pixel(vm.capture(), 216, 172) == BLUE)
    vm.key("end")
    vm.key("shift-home")
    vm.key("ctrl-c")
    time.sleep(0.15)
    vm.click(510, 32)
    wait_for(lambda: pixel(vm.capture(), 30, 107) == BLUE)
    vm.key("ctrl-l")
    vm.key("ctrl-v")
    vm.key("ret")
    loaded(vm, 1)
    link = wait_for(lambda: page(vm, "Ver escuelas profesionales"))
    vm.capture("demo-fips-pegar")
    vm.click(*link)
    loaded(vm, 2)
    wait_for(lambda: page(vm, "Ingenieria de Sistemas"))
    vm.click(408, 135)  # Demo FIPS selecciona la URL del servidor de prueba.
    vm.key("ret")
    loaded(vm, 3)
    wait_for(lambda: page(vm, "Ver escuelas profesionales"))


def restart(vm):
    desktop(vm)
    vm.click(335, 33)
    vm.type("write COMANDOS.TXT nota propia\n")
    wait_for(lambda: terminal_contains(vm, 320, "OK"))
    vm.click(497, 296)
    boots = vm.serial.read_bytes().count(b"[desktop] activo")
    for step, (value, action) in enumerate((("nota guardada", 89), ("borrador sin guardar", 109)), 1):
        vm.click(85, 33)
        vm.key("ctrl-a")
        vm.type(value)
        vm.click(514, 460)
        vm.click(540, 144)  # Reiniciar.
        vm.click(445, action)
        wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] activo") == step + boots)
    vm.click(52, 460)
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat FILE.TXT", b"\nnota guardada\n")
    command(vm, "cat COMANDOS.TXT", b"\nnota propia\n")
    start = vm.serial.stat().st_size
    command(vm, "ls /", b"COMANDOS.TXT")
    assert vm.serial.read_bytes()[start:].count(b"COMANDOS.TXT") == 1
    command(vm, "cat /prueba/pao.txt", b"me gustan los gatos. Tambien me gustan los perros")


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-demo-") as folder:
        disk = Path(folder) / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        drive = ("-drive", f"file={disk},format=raw,if=ide,index=1,werror=report", "-boot", "order=d")
        def boot(case, name, extra=("-nic", "none"), **options):
            run_guest(qemu, iso, case, f"demo-{name}.log", drive_args=drive + extra,
                      desktop_boot=True, **options)
            print("PASS demo", name, flush=True)
        boot(files_and_help, "archivos")
        boot(processes, "procesos")
        with test_server(8080, manual=False) as server:
            thread = Thread(target=server.serve_forever)
            thread.start()
            try:
                boot(clipboard, "portapapeles", NET_USER)
            finally:
                server.shutdown()
                thread.join()
        boot(restart, "reinicio", allow_reboot=True)


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
