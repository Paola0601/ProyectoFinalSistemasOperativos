"""Create a dedicated miniOS volume. Never replace an existing image."""
import argparse
from pathlib import Path
import stat

FORMATS = {
    "v1": (b"MINIOS-RAMFS-IMAGE-V1\0", 64 * 512),
    "v2": (b"MINIOS-RAMFS-IMAGE-V2\0", 128 * 512),
}


def create(path: Path, layout: str):
    signature, capacity = FORMATS[layout]
    try:
        stream = path.open("xb")
    except FileExistsError:
        metadata = path.lstat()
        if not stat.S_ISREG(metadata.st_mode):
            raise SystemExit(f"Imagen de miniOS invalida: {path}")
        with path.open("rb") as existing:
            marker = existing.read(len(signature))
        if (marker, metadata.st_size) not in FORMATS.values():
            raise SystemExit(f"Imagen de miniOS invalida: {path}")
        return
    with stream:
        stream.write(signature)
        stream.truncate(capacity)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--layout", choices=FORMATS, default="v1")
    args = parser.parse_args()
    create(args.image, args.layout)
