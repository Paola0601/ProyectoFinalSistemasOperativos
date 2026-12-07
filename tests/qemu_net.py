"""Controlled DNS and HTTP fixtures. The separate internet case uses real egress."""
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
from threading import Thread

from qemu_desktop import BLUE, pixel, region, run_guest, wait_for
from qemu_session import command
from qemu_tftp import serve_segment

ROOT = Path(__file__).resolve().parents[1]
DEVICE = ("-device", "ne2k_pci,netdev=lab", "-netdev")
NET_USER = DEVICE + ("user,id=lab",)
NOTE = b"Respuesta HTTP de laboratorio"


class HttpFixture(BaseHTTPRequestHandler):
    def do_GET(self):
        status = 404 if self.path == "/ausente" else 200
        count = {"/corto": len(NOTE) + 5, "/grande": 257}.get(self.path, len(NOTE))
        self.send_response(status)
        self.send_header("Content-Length", str(count))
        self.end_headers()
        self.wfile.write(NOTE)

    def log_message(self, *_):
        pass


def checksum(data):
    if len(data) % 2:
        data += b"\0"
    total = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while total > 65535:
        total = (total & 65535) + (total >> 16)
    return ~total & 65535


def dns_fixture(frame):
    query = frame[42:]
    data_end = query.find(b"\0", 12)
    if data_end < 0 or query[13:18] == b"lento":
        return None
    question = query[12:data_end + 5]
    deny = query[13:20] == b"ausente"
    reply = query[:2] + struct.pack("!HHHHH", 0x8183 if deny else 0x8180, 1, not deny, 0, 0)
    reply += question
    if not deny:
        reply += bytes.fromhex("c00c 0001 0001 0000003c 0004 c0000201")
    udp = struct.pack("!HHHH", 53, int.from_bytes(frame[34:36], "big"), 8 + len(reply), 0) + reply
    ip = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(udp), 0, 0, 64, 17, 0,
                     frame[30:34], frame[26:30])
    ip = ip[:10] + struct.pack("!H", checksum(ip)) + ip[12:]
    return frame[6:12] + bytes.fromhex("52550a000202 0800") + ip + udp


def dns_case(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "netinfo", b"ARP puerta de enlace: OK")
    command(vm, "resolve aula.test", b"aula.test -> 192.0.2.1")
    command(vm, "resolve ausente.test", b"nombre DNS inexistente")
    command(vm, "resolve lento.test", b"tiempo de espera DNS agotado")


def http_case(vm, port):
    vm.wait_serial(b"miniOS> ")
    command(vm, f"httpget 10.0.2.2 {port} /nota nota.txt", b"Descarga HTTP guardada")
    command(vm, "cat nota.txt", NOTE)
    command(vm, f"httpget 10.0.2.2 {port} /ausente error.txt", b"no devolvio 200")
    command(vm, f"httpget 10.0.2.2 {port} /corto error.txt", b"descarga HTTP truncada")
    command(vm, f"httpget 10.0.2.2 {port} /grande error.txt", b"supera la capacidad")
    command(vm, "cat error.txt", b"no encontrado")


def main(qemu, iso, internet=False):
    suffix = "internet" if internet else "laboratorio"

    def restored(vm):
        vm.wait_serial(b"miniOS> ")
        command(vm, "cat nota.txt", b"success" if internet else NOTE)
        vm.type("desktop\n")
        vm.wait_serial(b"[desktop] activo")
        vm.absolute = True
        vm.click(285, 33)
        vm.click(61, 157)
        vm.key("ret")
        wait_for(lambda: pixel(vm.capture(), 236, 192) == BLUE)
        frame = vm.capture(f"nota-http-{suffix}-en-wtext")
        assert any(bytes((231, 232, 223)) in row for row in region(frame, 240, 208, 120, 20))

    with tempfile.TemporaryDirectory(prefix="minios-http-") as dirname:
        disk = Path(dirname) / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        boot = ("-drive", f"file={disk},format=raw,if=ide,index=1,werror=report", "-boot", "order=d")
        if internet:
            def internet_case(vm):
                vm.wait_serial(b"miniOS> ")
                command(vm, "resolve detectportal.firefox.com", b"detectportal.firefox.com ->")
                command(vm, "httpget detectportal.firefox.com 80 /success.txt nota.txt", b"Descarga HTTP guardada")
                command(vm, "cat nota.txt", b"success")
            run_guest(qemu, iso, internet_case, "net-internet.log", drive_args=boot + NET_USER)
        else:
            with socket.socket() as listener, ThreadPoolExecutor(1) as pool:
                listener.bind(("127.0.0.1", 0))
                listener.listen(1)
                listener.settimeout(10)
                future = pool.submit(serve_segment, listener, dns_fixture)
                args = DEVICE + (f"socket,id=lab,connect=127.0.0.1:{listener.getsockname()[1]}",)
                run_guest(qemu, iso, dns_case, "net-dns.log", drive_args=args)
                assert future.result() >= 4

            with ThreadingHTTPServer(("127.0.0.1", 0), HttpFixture) as server:
                thread = Thread(target=server.serve_forever, daemon=True)
                thread.start()
                try:
                    run_guest(qemu, iso, lambda vm: http_case(vm, server.server_port),
                              "net-http.log", drive_args=boot + NET_USER)
                finally:
                    server.shutdown()
                    thread.join()
        run_guest(qemu, iso, restored, f"net-http-restored-{suffix}.log", drive_args=boot + ("-nic", "none"))
    print("PASS Internet: DNS, HTTP externo y nota persistente" if internet else
          "PASS red: ARP, DNS válido/inexistente/sin respuesta, HTTP 200/404/truncado/grande y persistencia")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve(), "--internet" in sys.argv[3:])
