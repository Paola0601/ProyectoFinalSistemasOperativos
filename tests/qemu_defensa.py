"""Exercise relative paths and Pinky through the actual guest shell."""
from pathlib import Path
import sys

from qemu_desktop import run_guest, wait_for
from qemu_web import scan


def case(vm):
    vm.wait_serial(b"miniOS> ")

    def run(line, expected):
        offset = vm.serial.stat().st_size
        for char in line + "\n":
            if char in "=;+>":
                vm.key({"=": "equal", ";": "semicolon", "+": "shift-equal", ">": "shift-dot"}[char])
            else:
                vm.type(char)
        wait_for(lambda: expected in vm.serial.read_bytes()[offset:] and
                         vm.serial.read_bytes().endswith(b"miniOS> "))

    run("mkdir prueba", b"\nOK\n")
    run("cd prueba", b"miniOS> ")
    run("pwd", b"\n/prueba\n")
    run("touch mayor.pky", b"\nOK\n")
    run("write mayor.pky a = 8; b = 5; si a > b imprimir a sino imprimir b", b"\nOK\n")
    run("cp mayor.pky copia.pky", b"\nOK\n")
    run("cp mayor.pky copia.pky", b"el archivo ya existe")
    run("cd ..", b"miniOS> ")
    run("spawn pinky prueba/copia.pky", b"Proceso creado")
    run("ps", b"pinky Ready")
    run("start", b"Pinky 8")
    run("ps", b"pinky Exited")
    run("cd /prueba", b"miniOS> ")
    run("ls", b"copia.pky")
    run("cd /ausente", b"carpeta no encontrada")
    run("pwd", b"\n/prueba\n")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(509, 460)
    vm.click(457, 162)
    vm.click(446, 69)
    ink = {(231, 232, 223), (134, 219, 195), (252, 165, 142)}

    def event():
        return scan(vm.capture(), 427, 81, 25, ink)

    wait_for(lambda: "Mutex adquirido" in event())
    for _ in range(3):
        vm.click(556, 149)
    wait_for(lambda: "hay ciclo" in event())
    vm.click(550, 69)
    wait_for(lambda: "Mutex adquirido" in event())


if __name__ == "__main__":
    run_guest(sys.argv[1], Path(sys.argv[2]).resolve(), case, "defensa-shell-pinky.log",
              drive_args=("-nic", "none"))
    print("PASS defensa: rutas, copia y PID de Pinky")
