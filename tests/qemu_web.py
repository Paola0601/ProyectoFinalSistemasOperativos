"""Test the guest browser using keyboard, mouse and pixels captured by QEMU."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from threading import Event, Thread

from qemu_desktop import BLUE, pixel, run_guest, wait_for, wheel
from qemu_session import command
from qemu_net import NET_USER

ROOT = Path(__file__).resolve().parents[1]
FONT = (ROOT / "src/desktop_draw.c").read_text()
MASKS = {tuple(map(int, bits.split(","))): letter for letter, bits in
         re.findall(r"\['([A-Za-z0-9])'-32\]=\{([0-9,]+)\}", FONT)}
MASKS[(0,) * 7] = " "
WEB_INK = {(231, 232, 223), (160, 230, 235), (255, 213, 144)}
NOTE = b"Nota desde una pagina"
FIPS_DIR = ROOT / "tests/fixtures/fips"
FIPS_PAGES = {f"/fips/{name}": FIPS_DIR / name for name in
              ("index.html", "escuelas.html", "fuentes.html")}


class Pages(BaseHTTPRequestHandler):
    def do_GET(self):
        mime = "text/html"
        status = 200
        if self.path in FIPS_PAGES:
            body = FIPS_PAGES[self.path].read_bytes()
        elif self.path == "/a/inicio.html":
            body = (b"<head><title>Pagina uno</title></head><h1>Inicio del navegador</h1>"
                    b"<p>Prueba de enlaces <a href='../dos.html?curso=so'>Abrir segunda pagina</a></p>"
                    b"<ul><li>Texto</li><li>Enlace</li></ul><style>.oculto { color: red }</style>")
        elif self.path == "/dos.html?curso=so":
            body = b"<title>Pagina dos</title><h1>Segunda pagina</h1>" + b"".join(
                f"<p>Linea de lectura {i}</p>".encode() for i in range(1, 39)
            ) + b"<p>Fin de la pagina</p>"
        elif self.path == "/lenta":
            self.server.entered.set()
            if self.server.manual:
                self.server.allow_slow.wait(5)
            body = b"<h1>Respuesta lenta</h1><p>El escritorio siguio activo</p>"
        elif self.path == "/nota":
            mime, body = "text/plain", NOTE
        elif self.path == "/truncada":
            body = b"<h1>Incompleta"
        elif self.path == "/grande":
            body = b"x" * 8193
        else:
            status, body = 404, b"No encontrada"
        self.send_response(status)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body) + (20 if self.path == "/truncada" else 0)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *_args):
        pass


def test_server(port=0, manual=True):
    server = ThreadingHTTPServer(("127.0.0.1", port), Pages)
    server.entered = Event()
    server.allow_slow = Event()
    server.manual = manual
    return server


def scan(frame, x, y, columns, ink=WEB_INK):
    letters = []
    for i in range(columns):
        glyph = tuple(sum(16 >> dx for dx in range(5)
                          if pixel(frame, x + i * 6 + dx, y + dy) in ink) for dy in range(7))
        letters.append(MASKS.get(glyph, "?"))
    return "".join(letters)


def page(view, target):
    x, y = 40, 194
    frame = view.capture()
    for row in range(14):
        text = scan(frame, x, y + row * 11, 72)
        if target in text:
            return x + text.index(target) * 6 + 2, y + row * 11 + 4


def address(vm, url):
    vm.key("ctrl-l")
    for i, piece in enumerate(url.split(":")):
        if i:
            vm.key("shift-semicolon")
        vm.type(piece)
    vm.key("ret")


def open_web(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(510, 32)
    wait_for(lambda: pixel(vm.capture(), 30, 107) == BLUE)


def loaded(vm, count):
    wait_for(lambda: vm.serial.read_bytes().count(b"[web] pagina lista") == count)


def local_case(vm, host):
    base = f"http://10.0.2.2:{host.server_port}"
    open_web(vm)
    address(vm, base + "/a/inicio.html")
    loaded(vm, 1)
    link = wait_for(lambda: page(vm, "Abrir segunda pagina"))
    assert page(vm, "Inicio del navegador")
    vm.capture("navegador-html")
    vm.click(*link)
    loaded(vm, 2)
    wait_for(lambda: page(vm, "Segunda pagina"))

    vm.move(216, 250)
    wheel(vm, "wheel-down")
    wait_for(lambda: not page(vm, "Segunda pagina"))
    vm.key("pgdn")
    wait_for(lambda: page(vm, "Linea de lectura 9") or page(vm, "Linea de lectura 10"))
    vm.key("end")
    wait_for(lambda: page(vm, "Fin de la pagina"))
    vm.click(483, 196)
    wait_for(lambda: page(vm, "Segunda pagina"))
    vm.move(483, 198)
    vm.button(True)
    vm.move(483, 355)
    vm.button(False)
    wait_for(lambda: page(vm, "Fin de la pagina"))

    vm.click(60, 135)
    loaded(vm, 3)
    wait_for(lambda: page(vm, "Inicio del navegador"))
    vm.click(122, 135)
    loaded(vm, 4)
    wait_for(lambda: page(vm, "Segunda pagina"))
    vm.click(190, 135)
    loaded(vm, 5)

    address(vm, base + "/lenta")
    assert host.entered.wait(3)
    vm.click(113, 459)
    vm.type("echo terminal viva\n")
    wait_for(lambda: "terminal viva" in scan(vm.capture(), 320, 322, 26, {(231, 232, 223)}))
    assert vm.serial.read_bytes().count(b"[web] pagina lista") == 5
    vm.capture("navegador-term-durante-carga")
    host.allow_slow.set()
    loaded(vm, 6)
    vm.click(510, 32)
    wait_for(lambda: page(vm, "Respuesta lenta"))

    for route, message in (("/ausente", "HTTP 404"), ("/truncada", "descarga HTTP truncada"),
                           ("/grande", "el archivo supera la capacidad")):
        address(vm, base + route)
        vm.wait_serial(("[web] " + message).encode())
        assert page(vm, "Respuesta lenta")
    address(vm, "https://example.com/")
    vm.wait_serial(b"[web] HTTPS requiere TLS y validar el certificado")

    # El intento HTTPS no sustituye la direccion de la pagina visible.
    for key in ("ctrl-l", "ctrl-x", "ctrl-z", "ctrl-y", "ctrl-v", "ret"):
        vm.key(key)
    loaded(vm, 7)
    wait_for(lambda: page(vm, "Respuesta lenta"))
    vm.click(335, 135)
    wait_for(lambda: page(vm, "Historial de esta sesion"))
    vm.click(100, 209)  # La primera pagina visitada.
    loaded(vm, 8)
    wait_for(lambda: page(vm, "Inicio del navegador"))

    address(vm, base + "/nota")
    loaded(vm, 9)
    wait_for(lambda: page(vm, NOTE.decode()))
    vm.click(255, 135)
    vm.type("web.txt\n")
    vm.wait_serial(b"[web] Nota guardada en disco")

    # El acceso rápido prepara la URL del servidor manual. La prueba usa
    # su propio puerto para poder convivir con una demo abierta en WSL.
    vm.click(408, 135)
    wait_for(lambda: "10" in scan(vm.capture(), 93, 155, 45, {(231, 232, 223)}))
    address(vm, base + "/fips/index.html")
    loaded(vm, 10)
    first_link = wait_for(lambda: page(vm, "Ver escuelas profesionales"))
    vm.capture("navegador-fips-portada")
    vm.click(*first_link)
    loaded(vm, 11)
    wait_for(lambda: page(vm, "Ingenieria de Sistemas"))
    assert page(vm, "Ciencia de la Computacion")
    vm.capture("navegador-fips-escuelas")
    vm.click(60, 135)
    loaded(vm, 12)
    sources_link = wait_for(lambda: page(vm, "Fuentes oficiales"))
    vm.click(*sources_link)
    loaded(vm, 13)
    wait_for(lambda: page(vm, "Portal de la FIPS"))

    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat web.txt", NOTE)
    command(vm, "ls", b"web.txt")


def offline_case(vm):
    open_web(vm)
    address(vm, "http://10.0.2.2/")
    vm.wait_serial(b"[web] NE2000 PCI no disponible")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")


def internet_case(vm):
    open_web(vm)
    address(vm, "http://detectportal.firefox.com/success.txt")
    vm.wait_serial(b"[web] Resolviendo DNS")
    loaded(vm, 1)
    wait_for(lambda: page(vm, "success"))
    vm.capture("navegador-internet")
    print("PASS navegador Internet: http://detectportal.firefox.com/success.txt -> success")


def main(qemu, iso, internet):
    if internet:
        run_guest(qemu, iso, internet_case, "web-internet.log", drive_args=NET_USER)
        return
    with tempfile.TemporaryDirectory(prefix="minios-web-") as temporary:
        disk = Path(temporary) / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        boot = ("-drive", f"file={disk},format=raw,if=ide,index=1,werror=report", "-boot", "order=d")
        with test_server() as server:
            thread = Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                run_guest(qemu, iso, lambda vm: local_case(vm, server),
                          "web-local.log", drive_args=boot + NET_USER)
            finally:
                server.allow_slow.set()
                server.shutdown()
                thread.join()
        def restored(vm):
            vm.wait_serial(b"miniOS> ")
            command(vm, "cat web.txt", NOTE)
        run_guest(qemu, iso, restored, "web-nota-restaurada.log", drive_args=boot + ("-nic", "none"))
        run_guest(qemu, iso, offline_case, "web-offline.log", drive_args=("-nic", "none"))
    print("PASS navegador local: HTML, enlace relativo, historial, scroll, TERM, errores, nota persistente y portal FIPS")


if __name__ == "__main__":
    if sys.argv[1:] == ["--serve"]:
        with test_server(8080, manual=False) as server:
            print("En miniOS abre NAVEGADOR, pulsa Demo FIPS y presiona Enter.", flush=True)
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                pass
    else:
        main(sys.argv[1], Path(sys.argv[2]).resolve(), "--internet" in sys.argv[3:])
