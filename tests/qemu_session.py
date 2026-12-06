"""Pruebas de energia, disco y ajustes con discos virtuales descartables."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from qemu_desktop import pixel, run_guest, wait_for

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
    vm.type("echo historial persistente\n")
    vm.click(514, 460)  # Configuracion.
    vm.click(444, 68)   # Hora 12h.
    vm.click(444, 88)   # Contraste real.
    wait_for(lambda: pixel(vm.capture(), 200, 400) == (8, 38, 44))
    vm.click(444, 124)  # Dispositivos.
    vm.capture("panel-dispositivos")
    vm.click(443, 148)  # Volver.
    vm.capture("panel-configuracion")
    vm.click(445, 144)  # Apagar.
    vm.click(445, 125)  # Cancelar.
    assert b"[power]" not in vm.serial.read_bytes()
    vm.click(445, 144)  # Apagar de nuevo.
    vm.capture("confirmar-apagado")
    vm.click(445, 89)   # Guardar y continuar.
    vm.wait_serial(b"[power] apagado solicitado")

def check_restart(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "cat FILE.TXT", b"\ncambio abierto\n")
    command(vm, "history", b"\necho historial persistente\n")
    command(vm, "config", b"Fondo: alto contraste")
    command(vm, "reloj", b"RTC: 01:05:")
    assert b" PM\n" in vm.serial.read_bytes()
    command(vm, "devices", b"USB: PCI sin sondeo USB PCI")
    assert b"Red: sin controlador PCI" in vm.serial.read_bytes()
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
    command(vm, "devices", b"Red: no detectado")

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
    command(vm, "touch limite", b"\nOK\n")
    command(vm, "write limite " + "a" * 100, b"\nOK\n")
    command(vm, "append limite " + "b" * 100, b"\nOK\n")
    command(vm, "append limite " + "c" * 56, b"\nOK\n")
    command(vm, "append limite d", b"capacidad insuficiente")
    command(vm, "cat limite", b"\n" + b"a" * 100 + b"b" * 100 + b"c" * 56 + b"\n")
    command(vm, "rm limite", b"\nOK\n")
    # El volumen tiene 2 notas en la raiz. Recuperar espacios antes de llenarlo.
    for name in ("FILE.TXT", "FILE2.TXT"):
        command(vm, "rm " + name, b"\nOK\n")
    for i in range(16):
        command(vm, f"touch item{i}", b"\nOK\n")
    command(vm, "touch item16", b"RAMFS lleno")
    command(vm, "syncfs", b"archivos guardados")

def make_usb_fixture(path):
    content = b"Archivo USB de laboratorio\n"
    image = bytearray(1440 * 1024)
    image[:11] = b"\xeb\x3c\x90miniOS  "
    struct.pack_into("<HBHBHHBHHHII", image, 11,
                     512, 1, 1, 2, 224, 2880, 0xF0, 9, 18, 2, 0, 0)
    image[38] = 0x29
    image[43:62] = b"LAB USB    FAT12   "
    image[510:512] = b"\x55\xaa"
    for first_sector in (1, 10):
        image[first_sector * 512:first_sector * 512 + 5] = b"\xf0\xff\xff\xff\x0f"
    root = 19 * 512
    image[root:root + 12] = b"USBTEST TXT\x20"
    struct.pack_into("<HI", image, root + 26, 2, len(content))
    image[33 * 512:33 * 512 + len(content)] = content
    path.write_bytes(image)


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-session-") as work:
        folder = Path(work)
        disk = folder / "notas.img"
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", disk], check=True)
        def launch(case, label, disk_path=disk, extra=(), **kwargs):
            run_guest(qemu, iso, case, f"session-{label}.log", drive_args=(
                "-drive", f"file={disk_path},format=raw,if=ide,index=1,werror=report",
                "-boot", "order=d", "-rtc", "base=2026-12-01T13:05:00") + extra, **kwargs)
        launch(write_on_exit, "shutdown", expect_exit=True)
        # USB real en PCI mas una unidad virtual, ambos descartables.
        usb = folder / "usb.img"
        make_usb_fixture(usb)
        launch(check_restart, "reboot", allow_reboot=True, extra=(
            "-nic", "user,model=e1000", "-device", "qemu-xhci",
            "-drive", f"if=none,id=usbdrive,file={usb},format=raw",
            "-device", "usb-storage,drive=usbdrive"))
        run_guest(qemu, iso, no_disk, "session-no-disk.log", drive_args=("-nic", "none"))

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
    print("PASS sesion: apagar, reabrir QEMU, reiniciar, RTC, ajustes, PCI, errores ATA, corrupcion y limites")

if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
