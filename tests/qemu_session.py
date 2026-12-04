"""Pruebas de energia, disco y ajustes con discos virtuales descartables."""
from pathlib import Path
import subprocess
import sys
import tempfile

from qemu_desktop import run_guest, wait_for

ROOT = Path(__file__).resolve().parents[1]

def command(vm, line, expected):
    start = vm.serial.stat().st_size
    vm.type(line + "\n")
    wait_for(lambda: expected in vm.serial.read_bytes()[start:] and
             vm.serial.read_bytes().endswith(b"miniOS> "))

def write_on_exit(vm):
    vm.wait_serial(b"miniOS> ")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(97, 75)
    vm.type("cambio abierto")
    vm.click(112, 460)
    vm.type("shutdown save\n")
    vm.wait_serial(b"[power] apagado solicitado")

def check_restart(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "cat FILE.TXT", b"\ncambio abierto\n")
    command(vm, "history", b"\nshutdown save\n")
    vm.type("reboot save\n")
    vm.wait_serial(b"[power] reinicio solicitado")
    wait_for(lambda: vm.serial.read_bytes().count(b"miniOS v") == 2 and
             vm.serial.read_bytes().endswith(b"miniOS> "))
    command(vm, "cat FILE.TXT", b"\ncambio abierto\n")

def no_disk(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "shutdown save", b"Falta el disco")
    command(vm, "shutdown cancel", b"Operacion cancelada")
    command(vm, "echo vivo", b"\nvivo\n")

def rejected_write(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "syncfs", b"Escritura ATA de archivos")
    command(vm, "reboot save", b"ERROR: ")
    command(vm, "reboot cancel", b"Operacion cancelada")
    command(vm, "cat FILE.TXT", b"\ncambio abierto\n")
    assert b"[power] reinicio solicitado" not in vm.serial.read_bytes()

def corrupt_disk(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "diskinfo", b"Copias corruptas; disco protegido")
    command(vm, "syncfs", b"Copias corruptas; disco protegido")

def full_ramfs(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "syncfs", b"archivos guardados")
    # El volumen tiene 2 notas en la raiz. Recuperar espacios antes de llenarlo.
    for name in ("FILE.TXT", "FILE2.TXT"):
        command(vm, "rm " + name, b"\nOK\n")
    for i in range(16):
        command(vm, f"touch item{i}", b"\nOK\n")
    command(vm, "touch item16", b"RAMFS lleno")
    command(vm, "syncfs", b"archivos guardados")

def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-session-") as work:
        folder = Path(work)
        disk = folder / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        def launch(case, label, disk_path=disk, **kwargs):
            run_guest(qemu, iso, case, f"session-{label}.log", drive_args=(
                "-drive", f"file={disk_path},format=raw,if=ide,index=1,werror=report",
                "-boot", "order=d"), **kwargs)
        launch(write_on_exit, "shutdown", expect_exit=True)
        launch(check_restart, "reboot", allow_reboot=True)
        run_guest(qemu, iso, no_disk, "session-no-disk.log")

        config = folder / "readonly.conf"
        config.write_text('[inject-error]\nevent = "write_aio"\nerrno = "30"\nimmediately = "on"\n')
        before = disk.read_bytes()
        launch(rejected_write, "readonly", f"blkdebug:{config}:{disk}")
        assert disk.read_bytes() == before

        copy = folder / "danado.img"
        data = bytearray(before)
        for sector in (1, 12):
            data[(sector + 1) * 512] ^= 1
        copy.write_bytes(data)
        launch(corrupt_disk, "corrupt", copy)
        assert copy.read_bytes() == data
        launch(full_ramfs, "full")
    print("PASS sesion: apagar, reabrir QEMU, reiniciar, errores ATA, copias corruptas y volumen lleno")

if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
