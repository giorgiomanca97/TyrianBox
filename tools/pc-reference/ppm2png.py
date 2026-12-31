"""Replaces every binary PPM in a folder with a PNG. Standard library only."""

import struct
import sys
import zlib
from pathlib import Path


def chunk(kind: bytes, body: bytes) -> bytes:
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))


def ppm_to_png(ppm: bytes) -> bytes:
    header, pixels = ppm.split(b"\n", 1)
    magic, width, height, maximum = header.split()
    width, height = int(width), int(height)
    if magic != b"P6" or maximum != b"255" or len(pixels) != width * height * 3:
        raise ValueError("not a complete 8-bit P6 image")
    stride = width * 3
    rows = b"".join(b"\0" + pixels[y * stride:(y + 1) * stride] for y in range(height))
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows))
        + chunk(b"IEND", b"")
    )


folder = Path(sys.argv[1])
count = 0
for path in sorted(folder.glob("*.ppm")):
    try:
        png = ppm_to_png(path.read_bytes())
    except ValueError as error:  # the last frame can be cut short when the game is stopped
        print(f"skipped {path.name}: {error}")
    else:
        path.with_suffix(".png").write_bytes(png)
        count += 1
    path.unlink()
print(f"{count} PNG files in {folder}")
if count == 0:
    sys.exit(1)
