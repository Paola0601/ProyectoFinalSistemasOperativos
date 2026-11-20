"""Compara el contador con y sin semáforo en QEMU mediante PS/2."""

import argparse
import json
import pathlib
import re
import socket
import subprocess
import tempfile
import time

from qemu_scheduler import wait_for


def main(qemu, iso, memory="128M", check_semaphore=False):
    results = iso.parent / "test-results"
    results.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="minios-sync-") as directory:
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
                        assert b"FAIL" not in boot, boot
                        if check_semaphore:
                            assert b"PASS semaforo: permisos, FIFO y cancelacion\n" in boot, boot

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
                        assert "  racetest - " in command("help")
                        assert "Uso: racetest" in command("racetest extra")
                        assert "Uso: racetest" in command("racetest protected extra")
                        assert frame_counts() == initial_frames
                        assert "OK" in command("touch nota")
                        assert "OK" in command("write nota contenido")
                        initial_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        for _ in range(3):
                            response = command("racetest")
                            assert "PASS racetest: actualizacion perdida reproducida" in response, response
                            assert "Esperado sin perdida: 20\nObtenido: 10\nActualizaciones perdidas: 10" in response, response
                            assert "sin mutex ni semaforo" in response
                            assert "racetest protected" in response
                            assert frame_counts() == initial_frames, "Fuga de pilas en racetest"
                            assert "\ncontenido\nminiOS> " in command("cat nota")
                            tasks = command("tasks")
                            assert len(re.findall(r"^7 [12] Finished 21 0 0$", tasks, re.MULTILINE)) == 2, tasks

                            response = command("racetest protected")
                            assert "PASS racetest protected: contador protegido" in response, response
                            assert "Esperado sin perdida: 20\nObtenido: 20\nActualizaciones perdidas: 0" in response, response
                            blocked = re.search(r"^Bloqueos observados: ([1-9]\d*)$", response, re.MULTILINE)
                            assert blocked, response
                            tasks = command("tasks")
                            assert len(re.findall(r"^7 [12] Finished \d+ \d+ 0$", tasks, re.MULTILINE)) == 2, tasks
                            assert frame_counts() == initial_frames, "Fuga de pilas con semáforo"
                            assert "\ncontenido\nminiOS> " in command("cat nota")
                        assert "PASS scheduler" in command("schedtest")
                        assert "PASS racetest protected" in command("racetest protected")
                        assert "PASS blocktest" in command("blocktest")
                        assert "PASS racetest" in command("racetest")
                        assert frame_counts() == initial_frames
                        final_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        assert final_ticks > initial_ticks
                        registers = hmp("info registers")
                        assert int(re.search(r"EFL=(\w+)", registers)[1], 16) & 0x200
                        assert int(re.search(r"CR0=(\w+)", registers)[1], 16) & 0x80000000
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
                (results / f"race-{memory}-serial.log").write_bytes(serial.read_bytes())
        print("PASS racetest: 10 sin protección, 20 con semáforo y memoria recuperada")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qemu")
    parser.add_argument("iso", type=pathlib.Path)
    parser.add_argument("memory", nargs="?", default="128M")
    parser.add_argument("--check-semaphore", action="store_true")
    args = parser.parse_args()
    main(args.qemu, args.iso.resolve(), args.memory, args.check_semaphore)
