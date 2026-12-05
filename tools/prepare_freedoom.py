"""Obtain the pinned optional engine and free game data outside the source tree."""
import hashlib
import io
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import urllib.request
import zipfile

ENGINE = "355cfbd16fac119718879239336ee2ea408886bd"
ENGINE_DIGEST = "ec16ce721436bf3fa4c338320afedd56a93c0b563a94ebf283718503c71ca780"
LICENSE_DIGEST = "8177f97513213526df2cf6184d8ff986c675afb514d4e68a404010521b880643"
ASSET = "https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip"
ASSET_DIGEST = "3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59"


def verified(path, url, digest, limit):
    if path.is_file():
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() == digest:
            return data
    with urllib.request.urlopen(url, timeout=30) as response:
        data = response.read(limit + 1)
    if len(data) > limit or hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"SHA-256 inesperado para {path.name}")
    update(path, data)
    return data


def update(path, content):
    if path.is_file() and path.read_bytes() == content:
        return
    with TemporaryDirectory(dir=path.parent) as directory:
        pending = Path(directory) / path.name
        pending.write_bytes(content)
        pending.replace(path)


def main(directory):
    directory.mkdir(parents=True, exist_ok=True)
    verified(directory / "PureDOOM.h",
             f"https://raw.githubusercontent.com/Daivuk/PureDOOM/{ENGINE}/PureDOOM.h",
             ENGINE_DIGEST, 5 * 1024 * 1024)
    verified(directory / "PureDOOM-LICENSE.txt",
             f"https://raw.githubusercontent.com/Daivuk/PureDOOM/{ENGINE}/LICENSE",
             LICENSE_DIGEST, 64 * 1024)
    archive = verified(directory / "freedoom.zip", ASSET, ASSET_DIGEST, 40 * 1024 * 1024)
    with zipfile.ZipFile(io.BytesIO(archive)) as package:
        update(directory / "freedoom2.wad", package.read("freedoom-0.13.0/freedoom2.wad"))
        update(directory / "freedoom-COPYING.txt", package.read("freedoom-0.13.0/COPYING.txt"))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
