"""ELF32 en CPL 3, llamadas al kernel, protección y limpieza."""
from pathlib import Path
import re
import sys

from qemu_desktop import run_guest
from qemu_session import command


def frame_count(vm):
    offset = vm.serial.stat().st_size
    command(vm, "framesinfo", b"Libres:")
    return re.findall(rb"[^\n]*Libres:[^\n]*", vm.serial.read_bytes()[offset:])


def case(vm):
    vm.wait_serial(b"miniOS> ")
    before = frame_count(vm)
    for _ in range(2):
        offset = vm.serial.stat().st_size
        command(vm, "userdemo", b"Salida de modo usuario: 0x00000007")
        assert b"Hola desde ELF32 en modo usuario" in vm.serial.read_bytes()[offset:]
        command(vm, "userdemo fallo", b"Fallo de modo usuario, vector 0x0000000E")
        command(vm, "userdemo tiempo", b"Tiempo limite de modo usuario")
    assert before and before == frame_count(vm)
    command(vm, "run counter 2", b"OK")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "echo operativo", b"\noperativo\n")


if __name__ == "__main__":
    run_guest(sys.argv[1], Path(sys.argv[2]).resolve(), case, "elf32-user.log")
    print("PASS usuario: ELF32, write/exit, fallo y tiempo limite, frames recuperados y escritorio operativo")
