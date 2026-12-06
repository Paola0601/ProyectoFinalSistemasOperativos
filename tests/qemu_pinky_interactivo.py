"""Check line editing and a real blocked Pinky task from two TERM windows."""
from pathlib import Path
import sys

from qemu_desktop import run_guest, wait_for
from qemu_session import command
from qemu_web import scan

INK = {(231, 232, 223), (134, 219, 195), (169, 189, 206)}


def ink_at(vm, x, y, width=27):
    return scan(vm.capture(), x, y, width, INK)


def terminal_contains(vm, x, message):
    frame = vm.capture()
    return any(message in scan(frame, x, y, 28, INK) for y in range(312, 423, 10))


def source(vm):
    vm.type("write comparar.pky leer a")
    vm.key("semicolon")
    vm.type(" leer b")
    vm.key("semicolon")
    vm.type(" comparar a b\n")


def check_deadlock_panel(vm):
    event_ink = INK | {(252, 165, 142)}

    def snapshot():
        frame = vm.capture()
        event = scan(frame, 427, 81, 25, event_ink).strip()
        owners = tuple(scan(frame, 470, y, 6, INK) for y in (108, 119))
        waiters = tuple(scan(frame, 541, y, 6, INK) for y in (108, 119))
        return event, owners, waiters

    vm.click(514, 460)
    vm.click(467, 166)
    vm.click(462, 70)
    wait_for(lambda: snapshot()[1][0] == "Hilo 1")
    assert snapshot()[1][1].strip() == "Nadie"
    vm.click(556, 149)
    wait_for(lambda: snapshot()[1] == ("Hilo 1", "Hilo 2"))
    vm.click(556, 149)
    wait_for(lambda: "Espera registrada" in snapshot()[0])
    assert snapshot()[2][1] == "Hilo 1"
    vm.click(556, 149)
    wait_for(lambda: "hay ciclo" in snapshot()[0])
    assert snapshot()[1:] == (("Hilo 1", "Hilo 2"), ("Hilo 2", "Hilo 1"))
    vm.capture("deadlocks-ciclo")
    vm.click(556, 149)
    wait_for(lambda: "Grupo de demo limpio" in snapshot()[0])
    assert all(cell.strip() == "Nadie" for row in snapshot()[1:] for cell in row)
    vm.capture("deadlocks-limpieza")
    vm.click(556, 149)
    assert "Grupo de demo limpio" in snapshot()[0]

    vm.click(471, 150)
    vm.click(467, 166)
    assert "Grupo de demo limpio" in snapshot()[0]
    vm.click(554, 70)
    wait_for(lambda: "Mutex adquirido" in snapshot()[0])
    for _ in range(12):
        vm.click(556, 149)
        if "sin ciclo" in snapshot()[0]:
            break
    else:
        raise AssertionError("La traza segura no llega al resultado")
    assert all(cell.strip() == "Nadie" for row in snapshot()[1:] for cell in row)
    assert ink_at(vm, 527, 131, 1) == "2"
    vm.capture("deadlocks-seguro")
    vm.click(601, 33)


def case(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "dmesg", b"teclado: PS/2 y IRQ1 activos")
    command(vm, "echo agc", b"\nagc\n")
    mark = vm.serial.stat().st_size
    for key in ("up", "left", "left", "delete", "b", "ret"):
        vm.key(key)
    wait_for(lambda: b"\nabc\n" in vm.serial.read_bytes()[mark:])
    mark = vm.serial.stat().st_size
    vm.type("echo " + "a" * 123 + "\n")
    wait_for(lambda: b"orden demasiado larga" in vm.serial.read_bytes()[mark:])
    assert b"\n" + b"a" * 122 + b"\n" not in vm.serial.read_bytes()[mark:]

    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(335, 33)
    vm.type("touch comparar.pky\n")
    source(vm)
    vm.type("run pinky comparar.pky\n")
    wait_for(lambda: terminal_contains(vm, 320, "Ingresa a"))
    vm.click(435, 33)
    vm.type("htop live\n")
    wait_for(lambda: "Blocked" in ink_at(vm, 143, 359, 8))
    assert ink_at(vm, 34, 359, 3) == "100"
    first_wait = ink_at(vm, 163, 379, 5)
    wait_for(lambda: ink_at(vm, 163, 379, 5) != first_wait)
    assert ink_at(vm, 170, 369, 2).strip() == "4"
    wait_for(lambda: ink_at(vm, 72, 369, 2).strip() == "0")
    vm.capture("pinky-blocked-dos-term")
    check_deadlock_panel(vm)
    assert ink_at(vm, 34, 359, 3) == "100"
    assert "Blocked" in ink_at(vm, 143, 359, 8)
    vm.click(70, 296)
    vm.type("9\n")
    assert "Blocked" in ink_at(vm, 143, 359, 8)
    vm.click(360, 297)
    vm.type("texto\n")
    wait_for(lambda: terminal_contains(vm, 320, "Escribe un entero"))
    assert "Blocked" in ink_at(vm, 143, 359, 8)
    vm.type("8\n")
    wait_for(lambda: terminal_contains(vm, 320, "Ingresa b"))
    vm.type("5\n")
    wait_for(lambda: terminal_contains(vm, 320, "Mayor 8"))
    wait_for(lambda: "Exited" in ink_at(vm, 143, 359, 8))
    assert ink_at(vm, 34, 359, 3) == "100"
    assert ink_at(vm, 170, 369, 2).strip() == "0"
    vm.capture("pinky-exited-dos-term")

    for a, b, expected in ((2, 7, "Mayor 7"), (4, 4, "Iguales 4")):
        vm.type("clear\nrun pinky comparar.pky\n")
        wait_for(lambda: terminal_contains(vm, 320, "Ingresa a"))
        vm.type(f"{a}\n{b}\n")
        wait_for(lambda: terminal_contains(vm, 320, expected))
    vm.type("clear\nrun pinky comparar.pky\n")
    wait_for(lambda: terminal_contains(vm, 320, "Ingresa a"))
    vm.key("ctrl-c")
    vm.type("echo libre\n")
    wait_for(lambda: terminal_contains(vm, 320, "libre"))
    vm.type("echo axc")
    for key in ("left", "backspace", "b", "ret"):
        vm.key(key)
    wait_for(lambda: terminal_contains(vm, 320, "abc"))
    vm.click(70, 296)
    vm.key("down")
    wait_for(lambda: ink_at(vm, 34, 359, 3) == "101")
    vm.click(213, 420)
    wait_for(lambda: ink_at(vm, 34, 359, 3) == "103")
    vm.capture("htop-con-barra")
    vm.click(196, 312)
    vm.type("echo segunda activa\n")
    wait_for(lambda: terminal_contains(vm, 34, "segunda activa"))
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "ps", b"103 0 pinky Killed")
    command(vm, "cat comparar.pky", b"leer a; leer b; comparar a b")
    vm.type("run pinky comparar.pky\n")
    vm.wait_serial(b"numero> ")
    vm.type("6\n3\n")
    vm.wait_serial(b"Mayor 6")


if __name__ == "__main__":
    run_guest(sys.argv[1], Path(sys.argv[2]).resolve(), case, "pinky-interactivo.log",
              drive_args=("-nic", "none"))
    print("PASS Pinky interactivo: cursor, espera, dos TERM, RAM, barra htop, dmesg y traza de deadlocks sin cancelar Pinky")
