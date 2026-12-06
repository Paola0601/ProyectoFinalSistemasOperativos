"""Create a disposable FAT32 disk with one MBR partition for miniOS."""
from pathlib import Path
import struct
import sys

DEMO32 = b"Lectura USB en miniOS\nSegunda linea desde FAT32\n"


def fat32_demo(path):
    start, blocks, fat, end = 2048, 70000, 540, 0x0fffffff
    root = start + 32 + 2 * fat
    last = 65538
    with path.open("x+b") as disk:
        disk.truncate((start + blocks) * 512)

        def put(lba, data, at=0):
            disk.seek(lba * 512 + at)
            disk.write(data)

        mbr = bytearray(512)
        mbr[450] = 0x0c
        struct.pack_into("<II", mbr, 454, start, blocks)
        mbr[510:] = b"\x55\xaa"
        put(0, mbr)
        boot = bytearray(512)
        boot[:3] = b"\xeb\x58\x90"
        struct.pack_into("<HBHB", boot, 11, 512, 1, 32, 2)
        struct.pack_into("<IIII", boot, 28, start, blocks, fat, 0)
        struct.pack_into("<I", boot, 44, 2)
        boot[510:] = b"\x55\xaa"
        put(start, boot)
        for copy in (0, 1):
            lba = start + 32 + copy * fat
            put(lba, struct.pack("<III", 0x0ffffff8, end, end))
            put(lba, struct.pack("<I", end), last * 4)
        entry = bytearray(32)
        entry[:11] = b"PRUEBA  TXT"
        entry[11] = 0x20
        struct.pack_into("<H", entry, 20, last >> 16)
        struct.pack_into("<HI", entry, 26, last & 0xffff, len(DEMO32))
        put(root, entry)
        put(root + last - 2, DEMO32)


if __name__ == "__main__":
    fat32_demo(Path(sys.argv[1]))
