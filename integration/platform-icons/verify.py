"""Check the shared artwork and PPC atlas without an SDK or game checkout."""
import csv
import hashlib
from pathlib import Path
import struct

SHARED = Path(__file__).resolve().parent
PPC = SHARED.parents[1] / "ports/ppc/platform-icons"
ATLAS = PPC / "atlas"
IDS = "ps3 xbox wiiu apk ios pc macos linux vita linux_handheld nx".split()


def dds(path, size):
    data = path.read_bytes()
    assert data[:4] == b"DDS " and data[84:88] == b"DXT3", path
    assert struct.unpack_from("<II", data, 12) == (size, size), path
    assert len(data) == 128 + size * size, path
    return data[128:]


def check_gx2(path, size, tile):
    data = path.read_bytes()
    assert len(data) == 24 + size * size, path
    assert struct.unpack(">4sHHHHBBBBII", data[:24]) == (
        b"GX2M", 1, 1, size, size, 1, 3, 9, tile, size * size, 0
    ), path


def main():
    sheet = dds(ATLAS / "menu_unc_platforms.dds", 256)
    check_gx2(ATLAS / "menu_unc_platforms.gx2", 256, 4)
    with (ATLAS / "cells.csv").open(newline="", encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    assert len(rows) == len(IDS)
    for i in range(16):
        x, y = i % 4 * 64, i // 4 * 64
        # Each BC2 block stores 4 x 4 pixels in 16 bytes.
        start = y // 4 * 1024 + x * 4
        cell = b"".join(sheet[j:j+256] for j in range(start, start + 16*1024, 1024))
        if i >= len(IDS):
            assert cell == bytes(4096), i
            continue
        row = rows[i]
        key = "unc_" + IDS[i]
        assert row["shortcut"] == key
        assert tuple(int(row[k]) for k in ("index", "x", "y")) == (i, x, y)
        uv = tuple(float(row[k]) for k in ("u0", "v0", "u1", "v1"))
        assert uv == tuple(v/256 for v in (x+.5, y+.5, x+63.5, y+63.5)), key
        png = (SHARED / "png" / (key + ".png")).read_bytes()
        assert png.startswith(b"\x89PNG\r\n\x1a\n") and png[25] == 6, key
        assert cell == dds(SHARED / "dds" / ("menu_" + key + ".dds"), 64), key
        check_gx2(PPC / "gx2" / ("menu_" + key + ".gx2"), 64, 2)
    for line in (PPC / "gx2.sha256").read_text().splitlines():
        digest, name = line.split("  ", 1)
        assert hashlib.sha256((PPC / name).read_bytes()).hexdigest() == digest, name
    print("11 RGBA PNGs, 11 DDS cells, 5 clear cells, UVs and GX2 assets verified")


if __name__ == "__main__":
    main()
