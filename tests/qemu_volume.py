"""Mount an independently encoded V1 disk and exercise the extended format."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

from qemu_desktop import run_guest
from qemu_session import command

ROOT = Path(__file__).resolve().parents[1]
WIDE = "a" * 100 + "b" * 100 + "c" * 100 + "d" * 100 + "e" * 80


def legacy_fixture(path):
    payload = bytearray(10 * 512)
    content = b"nota de una imagen anterior"
    struct.pack_into("<32sH256s", payload, 0, b"antigua.txt", len(content), content)
    disk = bytearray(64 * 512)
    struct.pack_into("<21s", disk, 0, b"MINIOS-RAMFS-IMAGE-V1\0")
    struct.pack_into("<III", disk, 512, 0x53464D52, 7, zlib.crc32(payload, 7))
    disk[1024:1024 + len(payload)] = payload
    path.write_bytes(disk)


def legacy_case(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "fsinfo", b"Capacidad por archivo: 256")
    command(vm, "cat antigua.txt", b"nota de una imagen anterior")


def wide_case(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "fsinfo", b"Capacidad por archivo: 480")
    command(vm, "touch larga.txt", b"\nOK\n")
    for i in range(0, len(WIDE), 100):
        command(vm, "append larga.txt " + WIDE[i:i+100], b"\nOK\n")
    command(vm, "append larga.txt f", b"capacidad insuficiente")
    for i in range(23):
        command(vm, f"touch nota{i}", b"\nOK\n")
    command(vm, "touch extra", b"RAMFS lleno")
    command(vm, "syncfs", b"archivos guardados")


def restored(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "fsinfo", b"Archivos: 24 de 24")
    command(vm, "cat larga.txt", b"\n" + WIDE.encode() + b"\n")


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-formatos-") as directory:
        old = Path(directory) / "antigua.img"
        new = Path(directory) / "amplia.img"
        legacy_fixture(old)
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", new, "--layout", "v2"], check=True)

        def boot(path, case, label):
            args = ("-drive", f"file={path},if=ide,index=1,format=raw,werror=report", "-boot", "order=d")
            run_guest(qemu, iso, case, label, drive_args=args)

        before = old.read_bytes()
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", old, "--layout", "v2"], check=True)
        boot(old, legacy_case, "volume-v1.log")
        assert old.read_bytes() == before
        boot(new, wide_case, "volume-v2.log")
        boot(new, restored, "volume-v2-restored.log")
    print("PASS volumen: lectura V1 intacta, 24 entradas, 480 bytes y reapertura de V2")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
