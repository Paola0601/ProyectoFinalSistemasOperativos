"""Comprueba IRQ0/IRQ1 reales mediante QMP y COM1."""
import json
import pathlib
import re
import socket
import subprocess
import tempfile
import time


def wait_for(probe):
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        result = probe()
        if result:
            return result
        time.sleep(0.02)
    raise AssertionError("QEMU timeout")


root = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="minios-irq-") as directory:
    folder = pathlib.Path(directory)
    serial = folder / "serial"
    endpoint = folder / "qmp"
    with subprocess.Popen([
        "qemu-system-i386", "-accel", "tcg", "-cdrom", str(root / "build/miniOS.iso"),
        "-m", "128M", "-fw_cfg", "name=opt/minios/console,string=1", "-display", "none", "-serial", "file:" + str(serial),
        "-qmp", "unix:" + str(endpoint) + ",server=on,wait=off", "-no-reboot"
    ]) as vm:
        try:
            wait_for(endpoint.exists)
            with socket.socket(socket.AF_UNIX) as connection:
                connection.settimeout(5)
                connection.connect(str(endpoint))
                with connection.makefile("rwb", buffering=0) as wire:
                    assert "QMP" in json.loads(wire.readline())

                    def qmp(command, **arguments):
                        wire.write((json.dumps(dict(execute=command, arguments=arguments)) + "\n").encode())
                        while True:
                            reply = json.loads(wire.readline())
                            assert "error" not in reply, reply
                            if "return" in reply:
                                return reply["return"]

                    def hmp(command):
                        return qmp("human-monitor-command", **{"command-line": command})

                    qmp("qmp_capabilities")
                    prompt = b"miniOS> "
                    wait_for(lambda: serial.exists() and serial.read_bytes().endswith(prompt))

                    def command(text):
                        start = serial.stat().st_size
                        for char in text + "\n":
                            key = {" ": "spc", "\n": "ret", "\b": "backspace"}.get(char, char)
                            assert hmp("sendkey " + key + " 10").strip() == ""
                            time.sleep(0.025)
                        wait_for(lambda: serial.stat().st_size > start and serial.read_bytes().endswith(prompt))
                        return serial.read_bytes()[start:]

                    assert b"  ticks - " in command("help")
                    first = int(re.search(rb"Ticks: (\d+)", command("ticks"))[1])
                    time.sleep(1.2)
                    second_reply = command("ticks")
                    second = int(re.search(rb"Ticks: (\d+)", second_reply)[1])
                    assert 60 <= second - first <= 400, (first, second)
                    assert b"PIT mHz: 99998" in second_reply
                    registers = hmp("info registers")
                    assert int(re.search(r"EFL=(\w+)", registers)[1], 16) & 0x200
                    info = command("info")
                    pic = hmp("info pic").lower()
                    master, slave = ("f8", "ef") if b"IRQ12" in info else ("fc", "ff")
                    assert re.search(r"pic0:.*imr=" + master, pic), pic
                    assert re.search(r"pic1:.*imr=" + slave, pic), pic
                    assert "irq_base=20" in pic.lower() and "irq_base=28" in pic.lower(), pic
                    print(pic)
                    print(registers)
                    for _ in range(12):
                        assert command("echo holx\ba") == b"echo holx\b \ba\nhola\n" + prompt
                    assert b"MAPA DE MEMORIA" in command("meminfo")
                    assert b"teclado PS/2, IRQ1 (" in info
                    assert b"EXCEPTION" not in serial.read_bytes()
                    print("PASS IRQ: ticks", first, second, "PIC masks, IF, PS/2 and meminfo")
                    qmp("quit")
                assert vm.wait(timeout=5) == 0
        finally:
            if vm.poll() is None:
                vm.terminate()
                vm.wait(timeout=5)
