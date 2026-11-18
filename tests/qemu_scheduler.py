"""Prueba colas, cesión cooperativa y Round Robin real desde la consola de MiniOS."""

import json
import pathlib
import re
import socket
import subprocess
import sys
import tempfile
import time


def wait_for(check):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        result = check()
        if result:
            return result
        time.sleep(0.02)
    raise AssertionError("QEMU no respondió dentro del tiempo esperado")


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-scheduler-") as directory:
        folder = pathlib.Path(directory)
        serial = folder / "serial.log"
        endpoint = folder / "qmp"
        serial.touch()
        with subprocess.Popen([
            qemu, "-accel", "tcg", "-cdrom", str(iso), "-m", "128M", "-display", "none",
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
                        assert b"PASS scheduler: cola y estados\n" in serial.read_bytes()
                        assert b"PASS scheduler: registros bajo IRQ0\n" in serial.read_bytes()

                        def command(text):
                            start = serial.stat().st_size
                            for char in text + "\n":
                                key = {" ": "spc", "\n": "ret"}.get(char, char)
                                assert hmp(f"sendkey {key} 10").strip() == ""
                                time.sleep(0.025)
                            wait_for(lambda: serial.stat().st_size > start and serial.read_bytes().endswith(prompt))
                            return serial.read_bytes()[start:].decode("ascii", errors="replace")

                        assert "Sin tareas registradas" in command("tasks")
                        help_output = command("help")
                        assert "  tasks - " in help_output and "  schedtest - " in help_output
                        assert "Uso: tasks" in command("tasks extra")
                        assert "Uso: schedtest" in command("schedtest extra")
                        initial_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        for _ in range(2):
                            response = command("schedtest")
                            assert "PASS scheduler\n" in response and "FAIL" not in response, response
                            trace = re.search(r"Secuencia: ([ABC]+)\n", response)[1]
                            assert len(trace) == 9 and all(trace.count(char) == 3 for char in "ABC"), response
                            rows = re.findall(r"^2 ([123]) Finished (\d+) (\d+) (\d+)$", response, re.MULTILINE)
                            assert len(rows) == 3, response
                            assert all(int(turns) > 1 and int(ticks) >= 3 and int(preemptions) > 0
                                       for _, turns, ticks, preemptions in rows), response
                            assert "Finished" in command("tasks")
                            print(response, end="")

                        final_ticks = int(re.search(r"Ticks: (\d+)", command("ticks"))[1])
                        assert final_ticks > initial_ticks
                        registers = hmp("info registers")
                        assert int(re.search(r"EFL=(\w+)", registers)[1], 16) & 0x200
                        assert "MAPA DE MEMORIA" in command("meminfo")
                        assert "Archivos:" in command("fsinfo")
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

        results = iso.parent / "test-results"
        results.mkdir(parents=True, exist_ok=True)
        (results / "scheduler-serial.log").write_bytes(serial.read_bytes())
        print("PASS scheduler: cola, estados, quantum, repetición, PIT y retorno a consola")


if __name__ == "__main__":
    main(sys.argv[1], pathlib.Path(sys.argv[2]).resolve())
