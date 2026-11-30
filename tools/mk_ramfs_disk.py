"""Create a dedicated miniOS volume. Never replace an existing image."""
from pathlib import Path
import stat
import sys

SIGNATURE = b"MINIOS-RAMFS-IMAGE-V1\0"
SIZE = 64 * 512


def create(path: Path):
    try:
        stream = path.open("xb")
    except FileExistsError:
        metadata = path.lstat()
        if not stat.S_ISREG(metadata.st_mode) or metadata.st_size != SIZE:
            raise SystemExit(f"Imagen de miniOS invalida: {path}")
        with path.open("rb") as existing:
            if existing.read(len(SIGNATURE)) != SIGNATURE:
                raise SystemExit(f"Imagen de miniOS invalida: {path}")
        return
    with stream:
        stream.write(SIGNATURE)
        stream.truncate(SIZE)


if __name__ == "__main__":
    create(Path(sys.argv[1]))
