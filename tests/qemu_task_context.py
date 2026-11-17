"""Comprueba la demo de cambio de contexto mediante el puerto serie de QEMU."""

import pathlib
import subprocess
import sys
import tempfile
import time


EXPECTED = "contexto: inicio\nA1\nB1\nA2\nB2\nPASS contexto\n"
PROMPT = "miniOS> "


def main(qemu, iso):
    with tempfile.TemporaryDirectory(prefix="minios-contexto-") as folder:
        serial = pathlib.Path(folder) / "serial.log"
        serial.touch()
        command = [qemu, "-accel", "tcg", "-cdrom", iso, "-m", "128M",
                   "-display", "none", "-serial", f"file:{serial}", "-monitor", "none",
                   "-no-reboot"]
        with subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                              text=True, encoding="utf-8", errors="replace") as guest:
            try:
                deadline = time.monotonic() + 20
                while time.monotonic() < deadline:
                    output = serial.read_text(encoding="ascii", errors="replace")
                    if PROMPT in output or "FAIL contexto" in output or guest.poll() is not None:
                        break
                    time.sleep(0.05)
            finally:
                if guest.poll() is None:
                    guest.terminate()
                try:
                    _, errors = guest.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    guest.kill()
                    _, errors = guest.communicate()

        output = serial.read_text(encoding="ascii", errors="replace")
        if EXPECTED in output and PROMPT in output.split(EXPECTED, 1)[1]:
            print(EXPECTED, end="")
            print("PASS retorno a la consola")
            return 0

        print("FAIL prueba de contexto en QEMU", file=sys.stderr)
        print(output or "(sin salida serie)", file=sys.stderr)
        if errors:
            print(errors, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
