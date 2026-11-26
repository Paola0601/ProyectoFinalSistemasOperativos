"""Comprueba bloqueo, despertar y recuperación de frames en QEMU mediante PS/2."""

import json
import pathlib
import re
import socket
import subprocess
import sys
import tempfile
import time

from qemu_scheduler import wait_for


def main(qemu, iso, memory="128M"):
    results = iso.parent / "test-results"
    results.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="minios-blocking-") as directory:
        folder = pathlib.Path(directory)
        serial = folder / "serial.log"
        endpoint = folder / "qmp"
        serial.touch()
        with subprocess.Popen([
            qemu, "-accel", "tcg", "-cdrom", str(iso), "-m", memory, "-display", "none",
            "-serial", f"file:{serial}", "-qmp", f"unix:{endpoint},server=on,wait=off", "-no-reboot"
        ], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as guest:
            try:
                wait_for(endpoint.exists)
                with socket.socket(socket.AF_UNIX) as connection:
                    connection.settimeout(8)
                    connection.connect(str(endpoint))
                    with connection.makefile("rwb", buffering=0) as wire:
                        assert "QMP" in json.loads(wire.readline())

                        def qmp(name, arguments=None):
                            wire.write((json.dumps({"execute": name, "arguments": arguments or {}}) + "\n").encode())
                            while True:
                                reply = json.loads(wire.readline())
                                assert "error" not in reply, reply
                                if "return" in reply:
                                    return reply["return"]

                        def hmp(text):
                            return qmp("human-monitor-command", {"command-line": text})

                        qmp("qmp_capabilities")
                        prompt = b"miniOS> "
                        wait_for(lambda: serial.read_bytes().endswith(prompt))
                        boot = serial.read_bytes()
                        assert b"PASS bloqueo: estados, contexto y pilas\n" in boot, boot
                        assert b"PASS bloqueo: reposo y despertar por IRQ0\n" in boot, boot
                        assert b"FAIL" not in boot, boot

                        def command(text):
                            start = serial.stat().st_size
                            for char in text + "\n":
                                key = {" ": "spc", "\n": "ret"}.get(char, char)
                                assert hmp(f"sendkey {key} 10").strip() == ""
                                time.sleep(0.025)
                            wait_for(lambda: serial.stat().st_size > start and serial.read_bytes().endswith(prompt))
                            return serial.read_bytes()[start:].decode("ascii", errors="replace")

                        def frame_counts():
                            response = command("framesinfo")
                            match = re.search(r"Total asignables: (0x[0-9A-Fa-f]+)\n"
                                              r"Libres: (0x[0-9A-Fa-f]+)\n"
                                              r"Ocupados: (0x[0-9A-Fa-f]+)", response)
                            assert match, response
                            return tuple(int(value, 16) for value in match.groups())

                        initial_frames = frame_counts()
                        paging = command("paginginfo")
                        tables = re.search(r"Tablas activas: (0x[0-9A-F]+)", paging)
                        assert tables, paging
                        assert initial_frames[2] == int(tables[1], 16) + 1, initial_frames
                        assert "Sin tareas registradas" in command("tasks")
                        assert "  blocktest - " in command("help")
                        assert "Uso: blocktest" in command("blocktest extra")
                        initial_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        for _ in range(2):
                            response = command("blocktest")
                            assert "PASS blocktest\n" in response and "FAIL" not in response, response
                            assert "Secuencia: WSRT\n" in response, response
                            assert len(re.findall(r"^5 [12] Finished \d+ \d+ \d+$", response, re.MULTILINE)) == 2, response
                            assert command("tasks").count("Finished") == 2
                            assert frame_counts() == initial_frames, "El bloqueo dejó frames ocupados"
                            print(response, end="")
                        # Comprobar que se puede cambiar de grupo y volver a bloquear.
                        assert "PASS scheduler" in command("schedtest")
                        assert "PASS blocktest" in command("blocktest")
                        assert frame_counts() == initial_frames
                        final_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        assert final_ticks > initial_ticks
                        registers = hmp("info registers")
                        assert int(re.search(r"EFL=(\w+)", registers)[1], 16) & 0x200
                        assert "EXCEPTION" not in serial.read_text(errors="replace")
                        qmp("quit")
                assert guest.wait(timeout=5) == 0
            finally:
                if guest.poll() is None:
                    guest.terminate()
                try:
                    guest.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    guest.kill()
                    guest.communicate()
                (results / "blocking-serial.log").write_bytes(serial.read_bytes())
        print("PASS bloqueo: contexto, despertar, reposo, cancelación y frames sin fugas")


if __name__ == "__main__":
    main(sys.argv[1], pathlib.Path(sys.argv[2]).resolve(), sys.argv[3] if len(sys.argv) > 3 else "128M")
