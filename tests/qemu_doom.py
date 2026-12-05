"""Verify Freedoom really runs in the miniOS guest and keyboard control returns."""
import pathlib
import sys
import time

from qemu_desktop import region, run_guest, wait_for


def game_view(vm, label=None):
    return b"".join(region(vm.capture(label), 0, 32, 640, 345))


def case(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(35, 33)
    vm.wait_serial(b"[freedoom] partida activa")
    time.sleep(0.5)
    before = game_view(vm, "freedoom-nivel")
    assert len({before[i:i + 3] for i in range(0, len(before), 3)}) > 64
    vm.qmp("human-monitor-command", **{"command-line": "sendkey right 500"})
    time.sleep(0.65)
    after = game_view(vm, "freedoom-despues-de-girar")
    assert sum(a != b for a, b in zip(before, after)) > len(before) // 12
    vm.key("f10")
    vm.wait_serial(b"[freedoom] de vuelta en miniOS")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("echo teclado recuperado\n")
    vm.wait_serial(b"\nteclado recuperado\n")

    vm.type("doom\n")
    wait_for(lambda: vm.serial.read_bytes().count(b"[freedoom] partida activa") == 2)
    vm.key("f10")
    wait_for(lambda: vm.serial.read_bytes().count(b"[freedoom] de vuelta en miniOS") == 2)
    vm.type("echo segundo retorno\n")
    vm.wait_serial(b"\nsegundo retorno\n")
    assert vm.serial.read_bytes().count(b"[freedoom] motor inicializado") == 1


if __name__ == "__main__":
    run_guest(sys.argv[1], pathlib.Path(sys.argv[2]).resolve(), case, "freedoom-serial.log",
              drive_args=("-nic", "none"))
    print("PASS Freedoom: nivel, giro con teclado, retorno al escritorio y reentrada desde la shell")
