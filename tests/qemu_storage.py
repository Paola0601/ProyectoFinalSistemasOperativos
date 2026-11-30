"""Verifica guardado y recuperacion en arranques independientes de QEMU."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from qemu_desktop import run_guest, wait_for

ROOT = Path(__file__).resolve().parents[1]
HEADERS = (1, 12)
SECTOR = 512


def command(vm, text, expected):
    pos = vm.serial.stat().st_size
    vm.type(text + "\n")
    wait_for(lambda: expected in vm.serial.read_bytes()[pos:] and
             vm.serial.read_bytes().endswith(b"miniOS> "))


def save_first(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "fsinfo", b"Disco virtual disponible")
    command(vm, "touch nota", b"\nOK\n")
    command(vm, "write nota primera", b"\nOK\n")
    command(vm, "syncfs", b"OK: archivos guardados en disco.")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(97, 75)
    vm.type("saludo grafico")
    vm.key("ctrl-s")
    vm.click(401, 178)
    vm.click(285, 33)
    vm.click(108, 253)
    vm.type("notas\n")
    vm.key("ret")  # La carpeta nueva queda seleccionada.
    vm.click(43, 253)
    vm.type("clase.txt\n")
    vm.key("ret")
    vm.type("texto en carpeta")
    vm.key("ctrl-s")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "write nota segunda", b"\nOK\n")
    command(vm, "syncfs", b"OK: archivos guardados en disco.")
    # Los cambios sin syncfs se quedan en RAM.
    command(vm, "write nota borrador", b"\nOK\n")


def read_version(expected):
    def case(vm):
        vm.wait_serial(b"miniOS> ")
        command(vm, "cat nota", b"\n" + expected + b"\n")
        command(vm, "cat FILE.TXT", b"\nsaludo grafico\n")
        command(vm, "cat notas/clase.txt", b"\ntexto en carpeta\n")
        command(vm, "rm notas", b"carpeta no vacia")
    return case


def reject_unmarked(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "fsinfo", b"Almacenamiento temporal")
    command(vm, "touch sin_disco", b"\nOK\n")
    command(vm, "syncfs", b"disco de miniOS no disponible.")


def boot(qemu, iso, disk, case, log):
    drive = f"file={disk},format=raw,if=ide,index=1,werror=report"
    run_guest(qemu, iso, case, log, drive_args=("-drive", drive, "-boot", "order=d"))


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-storage-") as folder:
        disk = Path(folder) / "dedicado.img"
        subprocess.run([sys.executable, ROOT / "tools" / "mk_ramfs_disk.py", disk], check=True)
        boot(qemu, iso, disk, save_first, "storage-save.log")
        data = disk.read_bytes()
        # Una copia mas reciente y la anterior con la nota grafica guardada.
        generations = [struct.unpack_from("<I", data, sector * SECTOR + 4)[0] for sector in HEADERS]
        assert sorted(generations) == [5, 6], generations
        subprocess.run([sys.executable, ROOT / "tools" / "mk_ramfs_disk.py", disk], check=True)
        assert disk.read_bytes() == data, "El generador modifico un disco existente"
        boot(qemu, iso, disk, read_version(b"segunda"), "storage-restore.log")

        newest = HEADERS[generations.index(6)]
        with disk.open("r+b") as stream:
            stream.seek((newest + 1) * SECTOR)
            stream.write(bytes([data[(newest + 1) * SECTOR] ^ 1]))
        boot(qemu, iso, disk, read_version(b"primera"), "storage-recovery.log")

        foreign = Path(folder) / "otro-disco.img"
        contents = b"DISCO AJENO" + bytes(64 * SECTOR - 11)
        foreign.write_bytes(contents)
        boot(qemu, iso, foreign, reject_unmarked, "storage-no-signature.log")
        assert foreign.read_bytes() == contents
    print("PASS disco: syncfs, Ctrl+S, reinicio, copia previa y disco ajeno intacto")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
