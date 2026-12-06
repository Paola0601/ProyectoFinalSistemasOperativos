"""Create the disposable, unpartitioned FAT12 demo for miniOS."""
import argparse
from pathlib import Path
import struct

SECTOR = 512
DEMO = b"Lectura USB en miniOS\nSegunda linea desde FAT12\n"
LONG_TEXT = b"".join(f"Linea USB {n:03}\n".encode() for n in range(180))


def image(files):
    disk = bytearray(2880 * SECTOR)
    disk[:11] = b"\xeb\x3c\x90MINIOS  "
    struct.pack_into("<HBHBHHBHHHII", disk, 11, 512, 1, 1, 2, 224, 2880, 0xF0, 9, 18, 2, 0, 0)
    disk[38:62] = b"\x29" + b"\x93\x24\x15\x01" + b"MINIOS DEMO" + b"FAT12   "
    disk[510:512] = b"\x55\xaa"
    fat = bytearray(9 * SECTOR)
    fat[:3] = b"\xf0\xff\xff"
    first = 2
    for slot, (name, content) in enumerate(files.items()):
        base, ext = name.split(".")
        label = f"{base:8}{ext:3}".encode("ascii")
        clusters = (len(content) + SECTOR - 1) // SECTOR
        # Saltos deliberados para verificar lectura de un archivo fragmentado.
        if first + 2 * clusters > 2848 or slot >= 224 or len(label) != 11:
            raise ValueError("El archivo no cabe en la imagen FAT12 de prueba")
        offset = 19 * SECTOR + slot * 32
        disk[offset:offset + 11] = label
        disk[offset + 11] = 0x20
        struct.pack_into("<HI", disk, offset + 26, first if clusters else 0, len(content))
        for i in range(clusters):
            cluster = first + 2 * i
            following = cluster + 2 if i + 1 < clusters else 0xFFF
            at = cluster + cluster // 2
            packed = int.from_bytes(fat[at:at + 2], "little")
            value = (packed & 0x000F) | (following << 4) if cluster & 1 else (packed & 0xF000) | following
            fat[at:at + 2] = value.to_bytes(2, "little")
            start = (33 + cluster - 2) * SECTOR
            chunk = content[i * SECTOR:(i + 1) * SECTOR]
            disk[start:start + len(chunk)] = chunk
        first += 2 * clusters
    disk[SECTOR:10 * SECTOR] = fat
    disk[10 * SECTOR:19 * SECTOR] = fat
    return disk


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    with args.path.open("xb") as file:
        file.write(image({"PRUEBA.TXT": DEMO, "LARGO.TXT": LONG_TEXT}))


if __name__ == "__main__":
    main()
