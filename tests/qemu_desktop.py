"""Arranca el escritorio real y verifica la salida de video y RAMFS en QEMU."""
import argparse
import contextlib
import json
import pathlib
import socket
import struct
import subprocess
import tempfile
import time
import zlib

from qemu_scheduler import wait_for

BLUE = (23, 69, 184)
GRAY = (82, 93, 101)
PADDLE = bytes((230, 107, 81))


class DesktopVM:
    def __init__(self, wire, serial, output):
        self.wire, self.serial, self.output = wire, serial, output
        assert "QMP" in json.loads(wire.readline())
        self.qmp("qmp_capabilities")
        self.x, self.y = 320, 240
        self.absolute = False

    def qmp(self, name, **args):
        self.wire.write((json.dumps(dict(execute=name, arguments=args)) + "\n").encode())
        while True:
            reply = json.loads(self.wire.readline())
            assert "error" not in reply, reply
            if "return" in reply:
                return reply["return"]

    def input(self, *events):
        self.qmp("input-send-event", events=events)

    def key(self, name):
        command = "sendkey " + name + " 10"
        assert self.qmp("human-monitor-command", **{"command-line": command}).strip() == ""
        time.sleep(0.025)

    def type(self, text):
        for char in text:
            n = {" ": "spc", "\n": "ret", ".": "dot"}.get(char, char)
            self.key("shift-" + n.lower() if n.isupper() else n)

    def move(self, x, y):
        if self.absolute:
            # QMP normaliza 0..32767. Apunta al centro del pixel pedido.
            ax = ((2 * x + 1) * 32768) // (2 * 640)
            ay = ((2 * y + 1) * 32768) // (2 * 480)
            self.input({"type": "abs", "data": {"axis": "x", "value": ax}},
                       {"type": "abs", "data": {"axis": "y", "value": ay}})
            time.sleep(0.08)
            return
        while (self.x, self.y) != (x, y):
            dx = min(118, max(-118, x - self.x))
            dy = min(118, max(-118, y - self.y))
            self.input({"type": "rel", "data": {"axis": "x", "value": dx}},
                       {"type": "rel", "data": {"axis": "y", "value": dy}})
            self.x += dx
            self.y += dy
            time.sleep(0.025)

    def button(self, down):
        self.input({"type": "btn", "data": {"button": "left", "down": down}})
        time.sleep(0.14)

    def click(self, x, y):
        self.move(x, y)
        self.button(True)
        self.button(False)

    def capture(self, label=None):
        path = self.output / "frame.ppm"
        self.qmp("screendump", filename=str(path))
        data = path.read_bytes()
        magic, size, depth, content = data.split(b"\n", 3)
        assert (magic, size, depth) == (b"P6", b"640 480", b"255"), (magic, size, depth)
        assert len(content) == 640 * 480 * 3
        if label:
            save_png(self.output / (label + ".png"), content)
        path.unlink()
        return content

    def read_vga_text(self):
        path = self.output / "vga-text.bin"
        command = f'pmemsave 0xb8000 4000 "{path}"'
        assert self.qmp("human-monitor-command", **{"command-line": command}).strip() == ""
        contents = path.read_bytes()[::2]
        path.unlink()
        return contents

    def wait_serial(self, expected):
        wait_for(lambda: expected in self.serial.read_bytes())


def save_png(path, rgb):
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload))

    lines = b"".join(b"\0" + rgb[i:i + 1920] for i in range(0, len(rgb), 1920))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">IIBBBBB", 640, 480, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(lines)) + chunk(b"IEND", b""))


def pixel(frame, x, y):
    i = 3 * (640 * y + x)
    return tuple(frame[i:i + 3])


def region(frame, x, y, w, h):
    return tuple(frame[3*(640*row+x):3*(640*row+x+w)] for row in range(y, y+h))


def assert_demo(vm):
    vm.wait_serial(b"miniOS> ")
    vm.capture("shell-arranque")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    assert any(mouse["current"] and mouse["absolute"] for mouse in vm.qmp("query-mice"))
    idle = vm.capture("escritorio")
    vm.move(23, 410)
    assert vm.capture() == idle, "El modo absoluto dibujo un segundo cursor"
    assert pixel(idle, 20, 150) != pixel(idle, 320, 216)
    vm.click(35, 33)  # DOOM pendiente
    changed = vm.capture()
    assert region(idle, 100, 457, 100, 8) != region(changed, 100, 457, 100, 8)
    vm.click(135, 33)
    vm.click(185, 33)
    initial = vm.capture()
    assert pixel(initial, 114, 184) == GRAY
    assert pixel(initial, 368, 102) == BLUE
    time.sleep(0.34)
    later = vm.capture("juegos-en-ventanas")
    assert region(initial, 114, 198, 188, 110) != region(later, 114, 198, 188, 110)
    assert region(initial, 370, 132, 180, 100) != region(later, 370, 132, 180, 100)

    # La tecla D se descarta para BRICK mientras SNAKE conserva el foco.
    paddle = region(later, 113, 316, 188, 4)
    assert any(PADDLE in row for row in paddle)
    def snake_row(frame):
        head = bytes((163, 237, 135))
        for row in range(132, 244):
            if head in region(frame, 372, row, 176, 1)[0]:
                return row
        raise AssertionError("Cabeza de SNAKE fuera de su superficie")

    vm.key("d")
    assert region(vm.capture(), 113, 316, 188, 4) == paddle
    snake_before = snake_row(vm.capture())
    vm.key("w")
    wait_for(lambda: snake_row(vm.capture()) != snake_before)
    assert region(vm.capture(), 113, 316, 188, 4) == paddle
    vm.click(145, 190)
    focused = vm.capture()
    assert pixel(focused, 114, 184) == BLUE and pixel(focused, 368, 102) == GRAY
    vm.key("d")
    time.sleep(0.15)
    assert region(vm.capture(), 113, 316, 188, 4) != paddle
    vm.move(145, 190)
    vm.button(True)
    vm.move(187, 233)
    vm.button(False)
    dragged = vm.capture()
    assert pixel(dragged, 156, 227) == BLUE and pixel(dragged, 114, 184) != BLUE
    vm.click(335, 234)  # Cerrar Brick desplazado.
    assert pixel(vm.capture(), 156, 227) != BLUE
    vm.click(550, 108)  # Cerrar Snake.

    vm.click(91, 75)
    vm.type("prueba gui ")
    vm.key("caps_lock")
    vm.key("a")
    vm.key("shift-b")
    vm.key("1")
    vm.key("caps_lock")
    vm.type("Cd")
    vm.key("ctrl-s")
    time.sleep(0.15)
    saved = vm.capture("editor-guardado")
    vm.click(401, 178)
    vm.click(91, 75)
    reopened = vm.capture()
    assert region(reopened, 220, 195, 150, 108) == region(saved, 220, 195, 150, 108)
    vm.click(53, 460)
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("cat FILE.TXT\n")
    vm.wait_serial(b"\nprueba gui Ab1Cd\n")
    vm.type("desktop\n")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] activo") == 2)
    vm.key("esc")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] de vuelta en la consola.") == 2)
    vm.type("deadlocktest safe\n")
    vm.wait_serial(b"PASS deadlocktest safe")
    vm.type("deadlocktest\n")
    vm.wait_serial(b"PASS deadlocktest: ciclo detectado")
    vm.type("pagingtest\n")
    vm.wait_serial(b"PASS pagingtest")
    vm.type("frametest\n")
    vm.wait_serial(b"PASS frametest")
    assert b"EXCEPTION" not in vm.serial.read_bytes()


def assert_recovery(vm):
    wait_for(lambda: b"Consola VGA" in vm.read_vga_text())
    vm.key("down")
    vm.key("ret")
    vm.wait_serial(b"miniOS> ")
    vm.type("info\n")
    vm.wait_serial(b"VGA modo texto 80x25")
    assert b"miniOS>" in vm.read_vga_text()
    vm.type("desktop\n")
    vm.wait_serial(b"Modo texto activo.")
    vm.type("echo recuperado\n")
    vm.wait_serial(b"\nrecuperado\n")
    assert b"recuperado" in vm.read_vga_text()
    assert b"[desktop] activo" not in vm.serial.read_bytes()


def assert_relative_mouse(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    assert any(mouse["current"] and not mouse["absolute"] for mouse in vm.qmp("query-mice"))
    before = vm.capture()
    vm.move(160, 82)
    assert vm.capture() != before, "No se dibujo el puntero PS/2 de respaldo"
    vm.click(97, 73)
    assert pixel(vm.capture(), 219, 174) == BLUE
    vm.click(56, 461)
    vm.wait_serial(b"[desktop] de vuelta en la consola.")


def run_guest(qemu, iso, case, log_name, vmport="on"):
    output = iso.parent / "test-results"
    output.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="minios-desktop-") as folder:
        endpoint = pathlib.Path(folder) / "qmp"
        serial = output / log_name
        serial.write_bytes(b"")
        args = [qemu, "-accel", "tcg", "-machine", "pc,vmport=" + vmport,
                "-cdrom", str(iso), "-m", "128M",
                "-vga", "std", "-display", "none", "-serial", f"file:{serial}",
                "-qmp", f"unix:{endpoint},server=on,wait=off", "-no-reboot"]
        guest = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        try:
            wait_for(endpoint.exists)
            with socket.socket(socket.AF_UNIX) as connection:
                connection.settimeout(6)
                connection.connect(str(endpoint))
                with connection.makefile("rwb", buffering=0) as wire:
                    vm = DesktopVM(wire, serial, output)
                    try:
                        case(vm)
                    except Exception:
                        with contextlib.suppress(Exception):
                            vm.qmp("screendump", filename=str(output / "fallo.ppm"))
                            command = 'pmemsave 0xb8000 4000 "' + str(output / "vga-fallo.bin") + '"'
                            vm.qmp("human-monitor-command", **{"command-line": command})
                            words = (output / "vga-fallo.bin").read_bytes()[::2].decode("cp437")
                            print("\n".join(words[i:i+80].rstrip() for i in range(0, len(words), 80)))
                        raise
                    vm.qmp("quit")
            assert guest.wait(timeout=5) == 0
        finally:
            if guest.poll() is None:
                guest.terminate()
            guest.communicate(timeout=5)


def main(qemu, iso):
    run_guest(qemu, iso, assert_demo, "desktop-serial.log")
    print("PASS escritorio: arranque, grafica, raton, foco, apps, RAMFS y retorno a consola")
    run_guest(qemu, iso, assert_recovery, "recovery-serial.log")
    print("PASS recuperacion: misma ISO, VGA de texto y shell operativa")
    run_guest(qemu, iso, assert_relative_mouse, "relative-mouse-serial.log", vmport="off")
    print("PASS raton relativo: movimiento, cursor y clic sin VMport")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qemu")
    parser.add_argument("iso", type=pathlib.Path)
    args = parser.parse_args()
    main(args.qemu, args.iso.resolve())
