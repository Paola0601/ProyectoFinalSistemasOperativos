"""Comprueba la demo fija de deadlock y su control sin ciclo en QEMU."""

import argparse
import json
import pathlib
import re
import socket
import subprocess
import tempfile
import time

from qemu_scheduler import wait_for


def main(qemu, iso, memory="128M"):
    results = iso.parent / "test-results"
    results.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="minios-sync-") as directory:
        folder = pathlib.Path(directory)
        serial = folder / "serial.log"
        endpoint = folder / "qmp"
        serial.touch()
        with subprocess.Popen([
            qemu, "-accel", "tcg", "-cdrom", str(iso), "-m", memory, "-fw_cfg", "name=opt/minios/console,string=1", "-display", "none",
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
                        assert "  deadlocktest - " in command("help")
                        assert "Uso: deadlocktest [safe]" in command("deadlocktest extra")
                        assert "Uso: deadlocktest [safe]" in command("deadlocktest safe extra")
                        assert frame_counts() == initial_frames
                        assert "OK" in command("touch nota")
                        assert "OK" in command("write nota contenido")
                        for _ in range(3):
                            response = command("deadlocktest")
                            assert "PASS deadlocktest: ciclo detectado" in response, response
                            for line in ["Detector: ciclo de 2 hilos", "TID 1 espera R2 de TID 2",
                                         "TID 2 espera R1 de TID 1"]:
                                assert line in response, response
                            assert "Grupo de demo cancelado desde el kernel" in response
                            assert "Pilas y propietarios liberados; sin ciclos tras limpiar" in response
                            assert frame_counts() == initial_frames, "Fuga tras cancelar deadlock"
                            assert "Sin tareas registradas" in command("tasks")
                            response = command("deadlocktest safe")
                            assert "Hilos terminados: 2" in response
                            assert "Detector: sin ciclo" in response
                            assert "PASS deadlocktest safe: sin espera circular" in response
                            assert "Grupo de demo cancelado" not in response
                            assert command("tasks").count("Finished") == 2
                            assert frame_counts() == initial_frames, "Fuga en control sin ciclo"
                            assert "\ncontenido\nminiOS> " in command("cat nota")
                        assert "PASS racetest protected" in command("racetest protected")
                        assert "PASS scheduler" in command("schedtest")
                        assert "PASS blocktest" in command("blocktest")
                        assert "PASS deadlocktest:" in command("deadlocktest")
                        assert frame_counts() == initial_frames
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
                (results / f"deadlock-demo-{memory}-serial.log").write_bytes(serial.read_bytes())
        print("PASS demo deadlock: detector de Leon, reporte real, control sin ciclo y limpieza")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qemu")
    parser.add_argument("iso", type=pathlib.Path)
    parser.add_argument("memory", nargs="?", default="128M")
    args = parser.parse_args()
    main(args.qemu, args.iso.resolve(), args.memory)
