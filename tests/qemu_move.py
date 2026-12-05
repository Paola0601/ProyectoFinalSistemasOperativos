"""Validate FILES and mv against the same RAMFS and a disposable disk."""
from pathlib import Path
import subprocess
import sys
import tempfile

from qemu_desktop import run_guest
from qemu_session import command


def move_from_files(vm):
    vm.wait_serial(b"miniOS> ")
    for line in ("mkdir carpeta", "mkdir destino", "touch carpeta/nota", "write carpeta/nota conservado"):
        command(vm, line, b"\nOK\n")
    command(vm, "mv carpeta destino", b"ya existe")
    command(vm, "mv carpeta carpeta/hijo", b"invalidos")
    command(vm, "mv carpeta ausente/otra", b"no encontrado")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(163, 460)
    vm.key("f2")
    vm.type("cancelado")
    vm.key("esc")
    vm.key("f2")
    vm.type("renombrada\n")
    vm.key("f3")
    vm.type("destino/renombrada\n")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat destino/renombrada/nota", b"\nconservado\n")
    command(vm, "cat cancelado/nota", b"no encontrado")


def restored(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "cat destino/renombrada/nota", b"\nconservado\n")


def reject_write(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "mv destino movido", b"fallo de disco")
    command(vm, "cat movido/renombrada/nota", b"no encontrado")
    command(vm, "cat destino/renombrada/nota", b"\nconservado\n")


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-mv-") as directory:
        root = Path(directory)
        disk = root / "notas.img"
        subprocess.run([sys.executable, Path(__file__).resolve().parents[1] /
                        "tools/mk_ramfs_disk.py", disk], check=True)

        def boot(path, case, log):
            args = ("-boot", "order=d", "-drive", f"file={path},if=ide,index=1,format=raw,werror=report")
            run_guest(qemu, iso, case, log, drive_args=args)

        boot(disk, move_from_files, "move-files.log")
        boot(disk, restored, "move-restored.log")
        before = disk.read_bytes()
        config = root / "readonly.conf"
        config.write_text('[inject-error]\nevent = "write_aio"\nerrno = "30"\nimmediately = "on"\n')
        boot(f"blkdebug:{config}:{disk}", reject_write, "move-readonly.log")
        assert disk.read_bytes() == before
    print("PASS mv: FILES, directorios, cancelacion, persistencia y escritura fallida")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
