"""Arranca el escritorio real y verifica la salida de video y RAMFS en QEMU."""
import argparse
import contextlib
import json
import pathlib
import re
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
            n = {" ": "spc", "\n": "ret", ".": "dot", "_": "shift-minus", "/": "slash"}.get(char, char)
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
        path = self.output / (self.serial.stem + ".ppm")
        self.qmp("screendump", filename=str(path))
        data = path.read_bytes()
        magic, size, depth, content = data.split(b"\n", 3)
        assert (magic, depth) == (b"P6", b"255"), (magic, depth)
        width, height = map(int, size.split())
        self.resolution = width, height
        assert (width, height) in ((1024, 768), (800, 600), (640, 480)), size
        assert len(content) == width * height * 3
        if label:
            save_png(self.output / (label + ".png"), content, width, height)
        path.unlink()
        if (width, height) == (640, 480):
            return content
        # Regresar a las coordenadas logicas de los controles para las aserciones.
        source_columns = [3 * ((x * width + 639) // 640) for x in range(640)]
        rows = []
        for y in range(480):
            row = ((y * height + 479) // 480) * width * 3
            rows.append(b"".join(content[row + x:row + x + 3] for x in source_columns))
        return b"".join(rows)

    def read_vga_text(self):
        path = self.output / "vga-text.bin"
        command = f'pmemsave 0xb8000 4000 "{path}"'
        assert self.qmp("human-monitor-command", **{"command-line": command}).strip() == ""
        contents = path.read_bytes()[::2]
        path.unlink()
        return contents

    def wait_serial(self, expected):
        wait_for(lambda: expected in self.serial.read_bytes())


def save_png(path, rgb, width, height):
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload))

    lines = b"".join(b"\0" + rgb[i:i + width * 3] for i in range(0, len(rgb), width * 3))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(lines)) + chunk(b"IEND", b""))


def pixel(frame, x, y):
    i = 3 * (640 * y + x)
    return tuple(frame[i:i + 3])


def region(frame, x, y, w, h):
    return tuple(frame[3*(640*row+x):3*(640*row+x+w)] for row in range(y, y+h))


def stable_frame(vm, label=None):
    # La hora RTC cambia sin que se modifique la ventana ni el cursor.
    return vm.capture(label)[:449 * 640 * 3]


def assert_demo(vm):
    vm.wait_serial(b"miniOS> ")
    vm.capture("shell-arranque")
    assert vm.resolution == (1024, 768), vm.resolution
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    assert any(mouse["current"] and mouse["absolute"] for mouse in vm.qmp("query-mice"))
    idle = stable_frame(vm, "escritorio")
    vm.move(23, 410)
    assert stable_frame(vm) == idle, "El modo absoluto dibujo un segundo cursor"
    assert pixel(idle, 20, 150) != pixel(idle, 320, 216)
    vm.click(135, 33)
    vm.click(185, 33)
    initial = vm.capture()
    assert pixel(initial, 114, 184) == GRAY
    assert pixel(initial, 368, 102) == BLUE
    time.sleep(0.34)
    later = vm.capture("juegos-en-ventanas")
    assert region(initial, 114, 198, 188, 110) != region(later, 114, 198, 188, 110)
    assert region(initial, 370, 132, 180, 100) != region(later, 370, 132, 180, 100)

    vm.click(385, 33)
    shown = vm.capture()
    assert pixel(shown, 429, 292) == BLUE
    def counters_advance():
        newer = vm.capture()
        return (region(shown, 492, 406, 70, 7) != region(newer, 492, 406, 70, 7) and
                region(shown, 492, 418, 70, 7) != region(newer, 492, 418, 70, 7))
    wait_for(counters_advance)
    vm.capture("monitor-con-juegos")
    vm.click(608, 296)
    vm.click(335, 33)
    assert pixel(vm.capture(), 317, 292) == BLUE
    vm.type("touch pract.txt\n")
    vm.type("write pract.txt hola\n")
    vm.type("spawn counter 2\n")
    vm.capture("terminal-con-juegos")
    vm.click(497, 296)
    vm.click(385, 33)
    assert region(vm.capture(), 432, 342, 177, 8) != region(shown, 432, 342, 177, 8)
    vm.click(608, 296)
    vm.click(402, 108)  # Devuelve el foco a Snake.
    # La tecla D se descarta para BRICK mientras SNAKE conserva el foco.
    def paddle_position(frame):
        row = region(frame, 113, 316, 188, 1)[0]
        return next(x for x in range(188) if row[3*x:3*x+3] == PADDLE)

    paddle = paddle_position(later)
    def snake_row(frame):
        head = bytes((163, 237, 135))
        for row in range(132, 244):
            if head in region(frame, 372, row, 176, 1)[0]:
                return row
        raise AssertionError("Cabeza de SNAKE fuera de su superficie")

    vm.key("d")
    assert paddle_position(vm.capture()) == paddle
    snake_before = snake_row(vm.capture())
    vm.key("w")
    wait_for(lambda: snake_row(vm.capture()) != snake_before)
    assert paddle_position(vm.capture()) == paddle
    vm.click(145, 190)
    focused = vm.capture()
    assert pixel(focused, 114, 184) == BLUE and pixel(focused, 368, 102) == GRAY
    vm.key("d")
    time.sleep(0.15)
    assert paddle_position(vm.capture()) != paddle
    vm.move(145, 190)
    vm.button(True)
    vm.move(187, 233)
    vm.button(False)
    dragged = vm.capture()
    assert pixel(dragged, 156, 227) == BLUE and pixel(dragged, 114, 184) != BLUE
    vm.click(335, 234)  # Cerrar Brick desplazado.
    assert pixel(vm.capture(), 156, 227) != BLUE
    vm.click(550, 108)  # Cerrar Snake.

    vm.click(285, 33)
    assert pixel(vm.capture(), 31, 126) == BLUE
    vm.click(53, 190)  # Cuarto archivo: pract.txt, creado en TERM.
    vm.key("ret")
    wait_for(lambda: pixel(vm.capture(), 236, 192) == BLUE)
    vm.type("listo")
    vm.key("ctrl-s")
    vm.capture("archivos-y-editor")
    vm.click(417, 197)
    vm.click(211, 130)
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
    vm.type("cat pract.txt\n")
    vm.wait_serial(b"\nholalisto\n")
    vm.type("ps\n")
    vm.wait_serial(b"counter Ready")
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
    vm.type("start snake\n")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] activo") == 3)
    assert pixel(vm.capture(), 368, 102) == BLUE
    vm.click(335, 33)
    vm.type("start flap\n")
    wait_for(lambda: pixel(vm.capture(), 228, 250) == BLUE)
    vm.key("spc")
    vm.click(497, 296)
    vm.click(385, 33)
    wait_for(lambda: pixel(vm.capture(), 429, 292) == BLUE)
    vm.capture("procesos-de-juegos")
    vm.key("esc")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] de vuelta en la consola.") == 3)
    start = vm.serial.stat().st_size
    vm.type("ps\n")
    wait_for(lambda: vm.serial.stat().st_size > start and vm.serial.read_bytes().endswith(b"miniOS> "))
    table = vm.serial.read_bytes()[start:]
    for name in (b"brick", b"snake", b"flap"):
        rows = re.findall(rb"^([0-9]+) 0 " + name + rb" Exited 1 [0-9]+ ([0-9]+) 0 0$", table, re.M)
        assert rows and all(int(turns) > 0 for _, turns in rows), table
    assert len(set(re.findall(rb"^([0-9]+) 0 (?:brick|snake|flap) Exited", table, re.M))) == 4
    vm.type("desktop\n")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] activo") == 4)
    vm.click(335, 33)
    vm.type("echo uno\n")
    text_color = bytes((231, 232, 223))
    wait_for(lambda: any(text_color in row for row in region(vm.capture(), 320, 322, 35, 7)))
    first = region(vm.capture(), 316, 306, 188, 136)
    vm.click(435, 33)
    assert pixel(vm.capture(), 31, 292) == BLUE
    vm.type("echo dos\n")
    wait_for(lambda: any(text_color in row for row in region(vm.capture(), 34, 322, 35, 7)))
    assert region(vm.capture(), 316, 306, 188, 136) == first
    vm.key("esc")
    wait_for(lambda: vm.serial.read_bytes().count(b"[desktop] de vuelta en la consola.") == 4)
    assert b"EXCEPTION" not in vm.serial.read_bytes()


def assert_recovery(vm):
    def open_menu():
        if b"Consola VGA" in vm.read_vga_text(): return True
        vm.key("esc")
        return False
    wait_for(open_menu)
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
    vm.type("help\n")
    vm.wait_serial(b"Comandos disponibles:")
    wait_for(lambda: vm.serial.read_bytes().endswith(b"miniOS> "))
    live = vm.read_vga_text()
    vm.key("pgup")
    wait_for(lambda: vm.read_vga_text() != live)
    page = vm.read_vga_text()
    vm.key("home")
    wait_for(lambda: vm.read_vga_text() != page and b"miniOS v" in vm.read_vga_text())
    earliest = vm.read_vga_text()
    vm.key("down")
    wait_for(lambda: vm.read_vga_text() != earliest)
    vm.key("up")
    wait_for(lambda: vm.read_vga_text() == earliest)
    vm.key("end")
    wait_for(lambda: vm.read_vga_text() == live)
    assert b"[desktop] activo" not in vm.serial.read_bytes()


def wheel(vm, direction):
    for down in (True, False):
        vm.input({"type": "btn", "data": {"button": direction, "down": down}})
        time.sleep(0.03)


def assert_scrollback(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("clear\n")
    start = vm.serial.stat().st_size
    vm.type("help\n")
    wait_for(lambda: b"Comandos disponibles:" in vm.serial.read_bytes()[start:] and
             vm.serial.read_bytes().endswith(b"miniOS> "))
    live = stable_frame(vm)
    vm.key("pgup")
    wait_for(lambda: stable_frame(vm) != live)
    vm.key("pgdn")
    wait_for(lambda: stable_frame(vm) == live)
    wheel(vm, "wheel-up")
    wait_for(lambda: stable_frame(vm) != live)
    wheel(vm, "wheel-down")
    wait_for(lambda: stable_frame(vm) == live)
    vm.type("echo borrador")
    before = stable_frame(vm)
    vm.key("shift-up")
    wait_for(lambda: stable_frame(vm) != before)
    vm.key("end")
    wait_for(lambda: stable_frame(vm) == before)
    vm.type(" intacto\n")
    vm.wait_serial(b"\nborrador intacto\n")

    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(112, 460)
    vm.type("help procesos\n")
    vm.type("help archivos\n")
    # Indicador verde de la barra ubicada abajo en la salida actual.
    wait_for(lambda: pixel(vm.capture(), 502, 418) == (134, 219, 195))
    live = stable_frame(vm)
    vm.key("pgup")
    wait_for(lambda: stable_frame(vm) != live)
    vm.key("end")
    wait_for(lambda: stable_frame(vm) == live)
    vm.move(345, 345)
    wheel(vm, "wheel-up")
    wait_for(lambda: stable_frame(vm) != live)
    wheel(vm, "wheel-down")
    wait_for(lambda: stable_frame(vm) == live)

    vm.key("home")
    wait_for(lambda: stable_frame(vm) != live)
    oldest = stable_frame(vm)
    vm.key("down")
    wait_for(lambda: stable_frame(vm) != oldest and stable_frame(vm) != live)
    vm.key("up")
    wait_for(lambda: stable_frame(vm) == oldest)
    vm.key("end")
    wait_for(lambda: stable_frame(vm) == live)

    vm.move(500, 417)
    vm.button(True)
    vm.move(500, 313)
    wait_for(lambda: stable_frame(vm) == oldest)
    vm.button(False)
    wait_for(lambda: stable_frame(vm) == oldest)
    vm.click(500, 418)
    wait_for(lambda: stable_frame(vm) == live)

    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")


def assert_recall(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(112, 460)
    vm.type("touch historial\n")
    vm.type("write historial uno\n")
    vm.key("up")
    vm.key("backspace")
    vm.type("a\n")
    vm.type("touch borrador")
    vm.key("up")
    vm.key("down")
    vm.key("ret")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("cat historial\n")
    vm.wait_serial(b"\nuna\n")
    vm.type("ls\n")
    vm.wait_serial(b"borrador  0 bytes")


def assert_window_manager(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(112, 460)  # TERM anclado.
    wait_for(lambda: pixel(vm.capture(), 317, 292) == BLUE)
    vm.type("echo sesion\n")
    letters = bytes((231, 232, 223))
    wait_for(lambda: any(letters in row for row in region(vm.capture(), 320, 322, 38, 7)))
    vm.click(482, 298)  # Maximizar terminal.
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.type("echo " + "m" * 70 + "\n")
    # Una sola linea de 70 caracteres llega lejos del borde de la vista compacta.
    wait_for(lambda: any(letters in row for row in region(vm.capture(), 386, 64, 40, 7)))
    assert all(letters not in row for row in region(vm.capture(), 386, 71, 40, 3))
    vm.key("f11")
    wait_for(lambda: any(letters in row for row in region(vm.capture(), 372, 36, 40, 7)))
    vm.key("f11")
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.type("help procesos\n")
    wait_for(lambda: any(letters in row for row in region(vm.capture(), 32, 104, 170, 7)))
    vm.capture("terminal-maximizada")
    vm.click(604, 19)  # Restaurar tamano anterior.
    wait_for(lambda: pixel(vm.capture(), 317, 292) == BLUE)
    saved = region(vm.capture(), 316, 306, 188, 136)
    vm.click(466, 298)  # Minimizar.
    wait_for(lambda: pixel(vm.capture(), 317, 292) != BLUE)
    vm.click(221, 459)  # Recuperar desde la barra.
    wait_for(lambda: pixel(vm.capture(), 317, 292) == BLUE)
    assert region(vm.capture(), 316, 306, 188, 136) == saved
    vm.click(497, 298)

    vm.click(185, 33)
    vm.click(533, 108)
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.capture("snake-maximizado")
    vm.key("f11")
    wait_for(lambda: pixel(vm.capture(), 16, 14) == (10, 14, 20))
    assert pixel(vm.capture(), 20, 450) == (10, 14, 20)
    vm.capture("snake-pantalla-completa")
    vm.key("esc")
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.click(588, 20)  # Minimizar manteniendo su tamano.
    wait_for(lambda: pixel(vm.capture(), 16, 14) != BLUE)
    vm.click(385, 33)  # Comprueba que Snake sigue recibiendo turnos.
    frame = vm.capture()
    wait_for(lambda: region(vm.capture(), 492, 418, 65, 7) != region(frame, 492, 418, 65, 7))
    vm.click(220, 459)
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.click(619, 20)
    vm.click(608, 296)  # Cierra monitor.

    vm.click(173, 460)  # FILES anclado.
    wait_for(lambda: pixel(vm.capture(), 31, 126) == BLUE)
    vm.click(196, 132)
    wait_for(lambda: pixel(vm.capture(), 16, 14) == BLUE)
    vm.click(278, 102)
    vm.type("notas\n")
    vm.capture("explorador-amplio")
    vm.key("ret")
    vm.click(178, 103)
    vm.type("clase.txt\n")
    vm.key("ret")
    wait_for(lambda: pixel(vm.capture(), 236, 192) == BLUE)
    vm.type("una nota")
    vm.key("ctrl-s")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("cat notas/clase.txt\n")
    vm.wait_serial(b"\nuna nota\n")


def assert_duplicate_games(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(112, 460)
    vm.type("start snake\n")
    vm.click(112, 460)
    vm.type("start snake\n")
    vm.click(112, 460)
    vm.type("htop\n")
    frame = vm.capture("terminal-dos-instancias")
    assert pixel(frame, 308, 150) == GRAY
    assert pixel(frame, 368, 102) == GRAY
    assert pixel(frame, 317, 292) == BLUE

    # Cierra el segundo Snake mientras el primero avanza y TERM sigue abierto.
    vm.click(488, 155)
    wait_for(lambda: pixel(vm.capture(), 308, 150) != GRAY)
    frame = vm.capture()
    wait_for(lambda: region(vm.capture(), 500, 128, 52, 98) != region(frame, 500, 128, 52, 98))
    time.sleep(0.4)
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("htop\n")
    vm.wait_serial(b"snake juego-kernel Exited")
    wait_for(lambda: vm.serial.read_bytes().endswith(b"miniOS> "))
    rows = re.findall(rb"^(\d+) snake juego-kernel Exited (\d+) (\d+)$",
                      vm.serial.read_bytes(), re.M)
    assert len(rows) == 2 and rows[0][0] != rows[1][0], rows
    assert int(rows[0][2]) > int(rows[1][2]) > 0, rows


def assert_background(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(112, 460)
    vm.type("run counter 20\n")
    vm.type("run counter 4\n")
    vm.type("start snake\n")
    vm.click(112, 460)
    vm.type("start brick\n")
    vm.click(112, 460)
    vm.type("kill 100\n")
    vm.type("touch fondo\n")
    vm.type("htop\n")
    frame = vm.capture()
    assert pixel(frame, 368, 102) == GRAY
    assert pixel(frame, 114, 184) == GRAY
    assert pixel(frame, 317, 292) == BLUE
    time.sleep(1.5)
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    vm.type("htop\n")
    vm.wait_serial(b"counter fondo-kernel Exited")
    rows = re.findall(rb"^(\d+) counter fondo-kernel (Killed|Exited) \d+ (\d+)$",
                      vm.serial.read_bytes(), re.M)
    by_pid = {pid: (state, int(turns)) for pid, state, turns in rows}
    assert by_pid[b"100"][0] == b"Killed"
    assert by_pid[b"101"] == (b"Exited", 4)
    vm.type("ls\n")
    vm.wait_serial(b"fondo  0 bytes")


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


def run_guest(qemu, iso, case, log_name, vmport="on", drive_args=(), expect_exit=False, allow_reboot=False,
              desktop_boot=False):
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
        if not desktop_boot:
            args += ["-fw_cfg", "name=opt/minios/console,string=1"]
        if allow_reboot:
            args.remove("-no-reboot")
        guest = subprocess.Popen(args + list(drive_args), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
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
                    if not expect_exit:
                        vm.qmp("quit")
            assert guest.wait(timeout=5) == 0
        finally:
            if guest.poll() is None:
                guest.terminate()
            guest.communicate(timeout=5)


def main(qemu, iso):
    run_guest(qemu, iso, assert_demo, "desktop-serial.log")
    print("PASS escritorio: arranque, grafica, raton, foco, apps, RAMFS y retorno a consola")
    run_guest(qemu, iso, assert_window_manager, "window-manager-serial.log")
    print("PASS ventanas: barra, minimizado, maximizado, pantalla completa y explorador")
    run_guest(qemu, iso, assert_recall, "recall-serial.log")
    print("PASS historial: TERM recupera y edita ordenes y devuelve el borrador")
    run_guest(qemu, iso, assert_scrollback, "scrollback-serial.log")
    print("PASS salida anterior: consola, TERM, teclas, rueda y borrador intacto")
    run_guest(qemu, iso, assert_duplicate_games, "duplicate-games-serial.log")
    print("PASS juegos: dos PID independientes, TERM activa y cierre selectivo")
    run_guest(qemu, iso, assert_background, "procesos-fondo.log")
    print("PASS TERM: dos juegos y dos tareas de fondo, cancelar una y editar archivos")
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
