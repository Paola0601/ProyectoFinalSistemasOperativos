"""Comprueba la ISO de entrega, los atajos, la fecha, los temas y los procesos."""
from pathlib import Path
import subprocess
import sys
import tempfile

from qemu_desktop import pixel, run_guest, wait_for
from qemu_session import command
from qemu_web import scan

ROOT = Path(__file__).resolve().parents[1]
RTC = ("-rtc", "base=2026-11-30T13:05:00,clock=vm")
NO_NET = ("-nic", "none")
TEXT = {(231, 232, 223), (134, 219, 195), (169, 189, 206)}


def terminal_output(vm, text):
    frame = vm.capture()
    return any(text in scan(frame, 18, y, 91, TEXT) for y in range(34, 421, 10))


def workstation(vm):
    vm.wait_serial(b"[desktop] activo")
    assert b"miniOS> " not in vm.serial.read_bytes()
    vm.absolute = True
    frame = vm.capture("unificada-arranque")
    assert scan(frame, 562, 451, 10, {(134, 219, 195)}) == "30?11?2026"
    baseline = pixel(frame, 200, 400)

    vm.click(512, 460)
    vm.click(545, 88)  # Temas.
    for y, label in ((88, "morado"), (107, "rosado"), (126, "verde")):
        vm.click(460, y)
        changed = pixel(vm.capture(f"unificada-tema-{label}"), 200, 400)
        assert changed != baseline, label
        baseline = changed
    vm.click(446, 149)  # Volver.
    vm.click(450, 108)  # Guardar ajustes.
    vm.click(604, 34)   # Cierra Configuracion.

    vm.click(285, 32)  # Archivos.
    vm.click(85, 31)   # Bloc.
    vm.key("ctrl-a")
    vm.type("alpha")
    for key in ("ctrl-z", "ctrl-y", "ctrl-b"):
        vm.key(key)
    vm.type("x")
    vm.key("ctrl-a")
    vm.key("ctrl-x")
    editor_line = lambda: scan(vm.capture(), 241, 214, 21, TEXT).strip()
    wait_for(lambda: not editor_line())
    vm.key("ctrl-z")
    wait_for(lambda: editor_line() == "alphxa")
    vm.key("ctrl-y")
    wait_for(lambda: not editor_line())
    vm.key("ctrl-v")
    wait_for(lambda: editor_line() == "alphxa")
    vm.key("ctrl-s")
    wait_for(lambda: "Guardado en disco" in scan(vm.capture(), 240, 331, 28, TEXT))

    vm.click(110, 459)  # TERM, como tercera ventana.
    # La ventana sin maximizar permite que los procesos aparezcan en pantalla.
    vm.type("echo ")
    vm.key("ctrl-shift-v")
    vm.key("ret")
    wait_for(lambda: "alphxa" in scan(vm.capture(), 320, 322, 26, TEXT))
    vm.type("touch cancelado")
    vm.key("ctrl-c")
    vm.type("echo vivo\n")
    vm.click(483, 296)  # Maximiza TERM.
    wait_for(lambda: terminal_output(vm, "vivo"))
    vm.type("help red\n")
    wait_for(lambda: terminal_output(vm, "httpget"))
    assert terminal_output(vm, "resolve")
    vm.type("htop\n")
    wait_for(lambda: terminal_output(vm, "archivos app?kernel"))
    assert terminal_output(vm, "bloc app?kernel")
    vm.capture("unificada-terminal")
    vm.click(604, 20)  # Restaura TERM.
    vm.click(211, 129)  # Solo cierra Archivos.
    vm.click(110, 459)
    vm.click(483, 296)
    vm.type("htop\n")
    wait_for(lambda: terminal_output(vm, "archivos app?kernel Exited"))
    assert terminal_output(vm, "bloc app?kernel Ready")
    vm.click(601, 20)
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat FILE.TXT", b"\nalphxa\n")
    command(vm, "cat cancelado", b"ERROR: archivo no encontrado")
    command(vm, "reloj", b"Fecha: 30/11/2026")
    command(vm, "devices", b"USB: sin controlador")


def restored(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "cat FILE.TXT", b"\nalphxa\n")
    command(vm, "config", b"Tema: Verde")


def usb(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "devices", b"USB: UHCI sin dispositivo")
    vm.qmp("device_add", driver="usb-mouse", bus="prueba-usb.0", id="mouse-prueba")
    command(vm, "devices", b"USB: UHCI conectado")
    assert b"Almacenamiento USB: abre Archivos > USB" in vm.serial.read_bytes()


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-unificada-") as folder:
        disk = Path(folder) / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        drive = ("-drive", f"file={disk},format=raw,if=ide,index=1,werror=report", "-boot", "order=d")
        run_guest(qemu, iso, workstation, "unificada.log", desktop_boot=True, drive_args=drive + RTC + NO_NET)
        run_guest(qemu, iso, restored, "unificada-restaurada.log", drive_args=drive + RTC + NO_NET)
    run_guest(qemu, iso, usb, "unificada-usb.log",
              drive_args=NO_NET + ("-device", "piix3-usb-uhci,id=prueba-usb"))
    print("PASS version unificada: arranque, fecha, temas, procesos, atajos y deteccion UHCI")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
