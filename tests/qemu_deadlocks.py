"""Verifica la detección de ciclos y el retorno a la consola en QEMU."""

import pathlib
import subprocess
import sys
import tempfile

from qemu_scheduler import wait_for


EXPECTED = (
    "PASS deadlock: ciclos de dos y tres hilos",
    "PASS deadlock: espera normal, entrega y memoria",
)


def main(qemu, iso, memory="128M"):
    results = iso.parent / "test-results"
    results.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="minios-deadlocks-") as directory:
        serial = pathlib.Path(directory) / "serial.log"
        serial.touch()
        with subprocess.Popen([
            qemu, "-accel", "tcg", "-cdrom", str(iso), "-m", memory, "-display", "none",
            "-serial", f"file:{serial}", "-monitor", "none", "-no-reboot",
        ], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as guest:
            try:
                def read_result():
                    output = serial.read_text(errors="replace")
                    done = "miniOS> " in output or "FAIL deadlock" in output or "EXCEPTION" in output
                    return output if done or guest.poll() is not None else None

                output = wait_for(read_result)
                assert output.endswith("miniOS> "), output
                assert "FAIL" not in output and "EXCEPTION" not in output, output
                for line in EXPECTED:
                    assert line in output, output
                    print(line)
            finally:
                if guest.poll() is None:
                    guest.terminate()
                try:
                    guest.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    guest.kill()
                    guest.communicate()
                (results / f"deadlocks-{memory}-serial.log").write_bytes(serial.read_bytes())


if __name__ == "__main__":
    memory = sys.argv[3] if len(sys.argv) > 3 else "128M"
    main(sys.argv[1], pathlib.Path(sys.argv[2]).resolve(), memory)
