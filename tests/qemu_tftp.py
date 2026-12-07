"""Servidor TFTP aislado, descarga a RAMFS y persistencia en QEMU."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile

from qemu_desktop import BLUE, pixel, region, run_guest, wait_for
from qemu_session import command

ROOT = Path(__file__).resolve().parents[1]
NOTE = "Nota de prueba TFTP"


def download(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "descargar nota.txt", b"Descarga guardada: nota.txt")
    command(vm, "devices", b"Red: NE2000 activo")
    command(vm, "cat nota.txt", NOTE.encode())
    command(vm, "descargar nota.txt", b"ya existe el archivo local")
    command(vm, "descargar grande.txt", b"supera la capacidad")
    command(vm, "cat grande.txt", b"no encontrado")
    vm.type("shutdown discard\n")
    vm.wait_serial(b"[power] apagado solicitado")


def reopened(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "cat nota.txt", NOTE.encode())
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(285, 33)
    vm.click(61, 157)
    vm.key("ret")
    wait_for(lambda: pixel(vm.capture(), 236, 192) == BLUE)
    frame = vm.capture("nota-descargada-en-wtext")
    # El titulo y el contenido pertenecen a la nota abierta desde FILES.
    assert any(bytes((231, 232, 223)) in row for row in region(frame, 240, 208, 120, 20))
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    # La descarga persistida y COMANDOS.TXT ocupan dos entradas.
    command(vm, "cat COMANDOS.TXT", b"htop live")
    for i in range(14):
        command(vm, f"touch item{i}", b"\nOK\n")
    command(vm, "descargar otra.txt", b"RAMFS lleno")
    command(vm, "cat nota.txt", NOTE.encode())


def interrupted_transfer(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "descargar perdida.txt", b"descarga incompleta")
    command(vm, "cat perdida.txt", b"no encontrado")


def serve_segment(listener, datagram=None):
    """Conecta un segmento Ethernet descartable al backend socket de QEMU."""
    connection, _ = listener.accept()
    requests = 0
    with connection, connection.makefile("rwb") as stream:
        connection.settimeout(12)
        while True:
            header = stream.read(4)
            if not header:
                break
            assert len(header) == 4
            size, = struct.unpack("!I", header)
            frame = stream.read(size)
            assert len(frame) == size and size >= 14
            if frame[12:14] == b"\x08\x00":
                requests += 1
                reply = datagram(frame) if datagram else None
                if reply is None:
                    continue
            elif frame[12:14] == b"\x08\x06" and size >= 42 and frame[20:22] == b"\0\1":
                server = bytes.fromhex("52 55 0a 00 02 02")
                reply = frame[6:12] + server + frame[12:20] + b"\0\2"
                reply += server + frame[38:42] + frame[22:32]
            else:
                continue
            reply = reply.ljust(60, b"\0")
            stream.write(struct.pack("!I", len(reply)) + reply)
            stream.flush()
    return requests


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-red-") as dirname:
        work = Path(dirname)
        root = work / "exportado"
        root.mkdir()
        (root / "nota.txt").write_text(NOTE)
        (root / "grande.txt").write_bytes(b"x" * 257)
        disk = work / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        boot = ("-drive", f"file={disk},format=raw,if=ide,index=1,werror=report", "-boot", "order=d")
        net = ("-device", "ne2k_pci,netdev=lab", "-netdev")
        lab = ("user,id=lab,restrict=on,tftp=" + str(root),)
        run_guest(qemu, iso, download, "tftp-download.log", drive_args=boot + net + lab, expect_exit=True)
        before = disk.read_bytes()
        run_guest(qemu, iso, reopened, "tftp-reopened.log", drive_args=boot + ("-nic", "none"))
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener, ThreadPoolExecutor(1) as pool:
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            listener.settimeout(10)
            port = listener.getsockname()[1]
            replies = pool.submit(serve_segment, listener)
            run_guest(qemu, iso, interrupted_transfer, "tftp-timeout.log",
                      drive_args=boot + net + (f"socket,id=lab,connect=127.0.0.1:{port}",))
            assert replies.result() >= 1
        assert disk.read_bytes() == before
    print("PASS TFTP: NE2000, nota persistente en WTEXT, maximo, disco lleno y transferencia interrumpida")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
