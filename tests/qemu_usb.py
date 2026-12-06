"""Read FAT12 through the emulated UHCI/USB stack and exercise the desktop."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

from qemu_desktop import run_guest, wait_for
from qemu_session import command
from qemu_unificada import terminal_output
from qemu_web import scan

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mk_usb_fat12 import DEMO, LONG_TEXT, image
from mk_usb_fat32 import DEMO32, fat32_demo

INK = {(231, 232, 223), (134, 219, 195)}
CONTROLLER = ("-device", "piix3-usb-uhci,id=minios-usb")


def media(path, throttle=False):
    drive = f"if=none,file={path},id=usb-media,format=raw,readonly=on"
    if throttle:
        drive += ",throttling.bps-read=1024"
    return CONTROLLER + ("-drive", drive, "-device",
                         "usb-storage,id=pendrive,bus=minios-usb.0,drive=usb-media")


def read_and_copy(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "devices", b"USB: UHCI conectado")
    command(vm, "usbcat prueba.txt", DEMO)
    command(vm, "devices", b"USB: FAT12 legible")
    command(vm, "dmesg", b"usb: FAT12 montado en modo solo lectura")
    command(vm, "usbcat AUSENTE.TXT", b"ERROR: Archivo USB no encontrado")
    command(vm, "usbcat LARGO.TXT", LONG_TEXT)
    command(vm, "usbcat ROTA.TXT", b"ERROR: Cadena FAT12 invalida")
    command(vm, "usbcat GRANDE.TXT", b"ERROR: Archivo USB demasiado grande")
    command(vm, "cat PRUEBA.TXT", b"ERROR: archivo no encontrado")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True

    # USB desde la ventana de Archivos, archivo en modo lectura y copia explícita.
    vm.click(285, 32)
    vm.click(198, 147)
    wait_for(lambda: "PRUEBA?TXT" in scan(vm.capture(), 36, 159, 28, INK))
    vm.click(68, 164)
    wait_for(lambda: "Lectura USB en miniOS" in scan(vm.capture(), 34, 159, 28, INK))
    vm.capture("usb-fat12-archivos")
    vm.click(109, 248)
    wait_for(lambda: "Copiado a RAMFS" in scan(vm.capture(), 34, 263, 28, INK))
    vm.click(109, 248)
    wait_for(lambda: "Ya existe en RAMFS" in scan(vm.capture(), 34, 263, 28, INK))
    vm.key("esc")
    vm.key("esc")
    vm.wait_serial(b"[desktop] de vuelta en la consola.")
    command(vm, "cat PRUEBA.TXT", DEMO)
    command(vm, "syncfs", b"archivos guardados en disco")


def console_recovers(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "usbcat PRUEBA.TXT", b"ERROR: Formato USB incompatible")
    command(vm, "devices", b"USB: UHCI conectado")
    vm.type("desktop\n")
    vm.wait_serial(b"[desktop] activo")
    vm.absolute = True
    vm.click(109, 458)
    vm.click(482, 298)
    vm.type("usbcat PRUEBA.TXT\n")
    wait_for(lambda: terminal_output(vm, "Formato USB incompatible"))
    vm.type("echo terminal viva\n")
    wait_for(lambda: terminal_output(vm, "terminal viva"))


def unplug_during_read(vm):
    vm.wait_serial(b"miniOS> ")
    start = vm.serial.stat().st_size
    vm.type("usbcat LARGO.TXT\n")
    vm.wait_serial(b"[usb] leyendo LARGO.TXT")
    vm.qmp("device_del", id="pendrive")
    vm.wait_serial(b"ERROR: USB desconectado")
    assert b"Linea USB 000" not in vm.serial.read_bytes()[start:]
    command(vm, "devices", b"USB: UHCI sin dispositivo")
    command(vm, "dmesg", b"usb: USB desconectado")
    command(vm, "echo sigue operativo", b"\nsigue operativo\n")


def read_fat32(vm):
    vm.wait_serial(b"miniOS> ")
    command(vm, "usbcat PRUEBA.TXT", DEMO32)
    command(vm, "devices", b"USB: FAT32 legible")
    command(vm, "dmesg", b"usb: FAT32 montado en modo solo lectura")


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-usb-") as folder:
        temp = Path(folder)
        thumb = temp / "usb.img"
        ata = temp / "notas.img"
        bad = temp / "sin-formato.img"
        disk = image({"PRUEBA.TXT": DEMO, "LARGO.TXT": LONG_TEXT, "ROTA.TXT": b"a" * 1024,
                      "GRANDE.TXT": b"b" * 4097})
        # La primera entrada de ROTA apunta a sí misma en ambas copias de la FAT.
        root = 19 * 512
        first = int.from_bytes(disk[root + 2 * 32 + 26:root + 2 * 32 + 28], "little")
        assert first % 2 == 0
        for copy in (1, 10):
            offset = copy * 512 + first + first // 2
            disk[offset] = first & 0xff
            disk[offset + 1] = (disk[offset + 1] & 0xf0) | (first >> 8)
        thumb.write_bytes(disk)
        bad.write_bytes(bytes(len(disk)))
        digest = hashlib.sha256(disk).digest()
        subprocess.run([sys.executable, ROOT / "tools/mk_ramfs_disk.py", ata], check=True)
        boot = ("-boot", "order=d", "-nic", "none")
        data = ("-drive", f"file={ata},format=raw,if=ide,index=1,werror=report")
        run_guest(qemu, iso, read_and_copy, "usb-fat12.log", drive_args=boot + data + media(thumb))
        run_guest(qemu, iso, console_recovers, "usb-formato.log", drive_args=boot + media(bad))
        run_guest(qemu, iso, unplug_during_read, "usb-desconexion.log", drive_args=boot + media(thumb, True))
        run_guest(qemu, iso, lambda vm: (vm.wait_serial(b"miniOS> "), command(vm, "cat PRUEBA.TXT", DEMO)),
                  "usb-copia-persistente.log", drive_args=boot + data)
        assert hashlib.sha256(thumb.read_bytes()).digest() == digest
        fat32 = temp / "fat32.img"
        fat32_demo(fat32)
        before = hashlib.sha256(fat32.read_bytes()).digest()
        run_guest(qemu, iso, read_fat32, "usb-fat32.log", drive_args=boot + media(fat32))
        assert hashlib.sha256(fat32.read_bytes()).digest() == before
        print("PASS FAT32: particion MBR, cluster alto y volumen sin modificaciones")
    print("PASS USB: FAT12 solo lectura, archivo fragmentado, formato invalido, desconexion y copia a RAMFS")
    print("Contenido leido por el invitado:")
    print(DEMO.decode("ascii").rstrip())


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]).resolve())
