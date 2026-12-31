# /// script
# dependencies = ["pyserial", "pillow", "lz4"]
# ///
"""Records what the box shows, while it runs at full speed, as an animation or a picture.

    uv run tools/record.py now.png                                    one picture, 800x480
    uv run tools/record.py --seconds 6 now.gif                        an animation, 400x240
    uv run tools/record.py --script play.txt --at 40 --seconds 6 level.gif

The scripts are the same as for box.py, and --at says how many seconds after the start of the script
to begin. About ten seconds of a level fit in the box's memory, about four at the detail level Wild.
An animation has the pictures that the game draws, up to 35 per second, but not the ones in between,
because a GIF can't show 70. Recording takes 10 to 17% of the processor's time, which the line below
the picture includes.

With a script, the box saves nothing until it restarts, so its saved games and settings stay as they
are. It restarts at the end, unless --stay is given.
"""

import argparse
import struct
import sys
import time
import zlib
from pathlib import Path

import lz4.block
import serial
from PIL import Image

from box import connect, read_script

GAME, PANEL = (320, 200), (800, 480)
RING = 52
MAGIC = b"TBXMOVIE"
HEADER = struct.Struct("<4I10h")


def record(box: serial.Serial, steps: list[tuple[int, str]], at: float, seconds: float) -> bytes:
    """Plays the script, starts the recording on the way, and returns what the box sends."""
    steps = sorted([*steps, (int(at * 1000), f"record {max(1, int(seconds * 1000))}")], key=lambda step: step[0])
    start = time.monotonic()
    received = bytearray()
    while MAGIC not in received:
        elapsed = time.monotonic() - start
        while steps and steps[0][0] <= elapsed * 1000:
            box.write(steps.pop(0)[1].encode() + b"\n")
        received += box.read(4096)
        if elapsed > at + seconds + 20:
            sys.exit("The box didn't send a recording:\n" + received[-500:].decode("latin1"))
    log, _, rest = bytes(received).partition(MAGIC)
    print(log.decode("latin1").strip().splitlines()[-1])
    received = bytearray(rest)
    box.timeout = 10
    while len(received) < 4 or len(received) < 8 + struct.unpack_from("<I", received)[0]:
        part = box.read(65536 if len(received) < 4 else min(65536, 8 + struct.unpack_from("<I", received)[0] - len(received)))
        if not part:
            sys.exit("The box stopped sending")
        received += part
    size = struct.unpack_from("<I", received)[0]
    data = bytes(received[4 : 4 + size])
    if zlib.crc32(data) != struct.unpack_from("<I", received, 4 + size)[0]:
        sys.exit("Checksum mismatch: some bytes were lost")
    return data


def ring() -> Image.Image:
    """The same ring as in giga.cpp"""
    middle = (RING - 1) / 2
    cover = [255 * min(max(2.5 - abs(((x - middle) ** 2 + (y - middle) ** 2) ** 0.5 - 23), 0), 1) for y in range(RING) for x in range(RING)]
    picture = Image.new("L", (RING, RING))
    picture.putdata([int(c) for c in cover])
    return picture


def pictures(data: bytes) -> list[tuple[int, Image.Image]]:
    """The time and the whole panel of every recorded picture"""
    found, at, last, palette, around = [], 0, b"", [], None
    white, cover = Image.new("RGB", (RING, RING), "white"), ring()
    while at < len(data):
        ms, size, colours, surroundings, *rings = HEADER.unpack_from(data, at)
        at += HEADER.size
        last = lz4.block.decompress(data[at : at + size], uncompressed_size=GAME[0] * GAME[1], dict=last)
        at += size
        if colours:
            palette = [v for (c,) in struct.iter_unpack("<H", data[at : at + colours])
                       for v in ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)]
            at += colours
        if surroundings:
            bits = lz4.block.decompress(data[at : at + surroundings], uncompressed_size=PANEL[0] * PANEL[1] // 8)
            around = Image.frombytes("1", PANEL, bits)
            at += surroundings
        panel = Image.new("RGB", PANEL)
        panel.paste((131, 129, 131), mask=around)
        game = Image.frombytes("P", GAME, last)
        game.putpalette(palette)
        # At the left edge if there is something beside it, otherwise in the middle
        left = 0 if around.crop((640, 0, 800, 480)).getbbox() else 80
        panel.paste(game.convert("RGB").resize((640, 400), Image.Resampling.NEAREST), (left, 40))
        for x, y in zip(rings[::2], rings[1::2]):
            if x >= 0:
                panel.paste(white, (x - RING // 2, y - RING // 2), cover)
        found.append((ms, panel))
    return found


def save_animation(name: Path, shown: list[tuple[int, Image.Image]]) -> None:
    small = [panel.resize((400, 240), Image.Resampling.BOX) for _, panel in shown]
    # One palette for all, from a few of them
    sample = Image.new("RGB", (400, 240 * 8))
    for i in range(8):
        sample.paste(small[i * (len(small) - 1) // 7], (0, 240 * i))
    palette = sample.quantize(255, dither=Image.Dither.NONE)
    frames = [picture.quantize(palette=palette, dither=Image.Dither.NONE) for picture in small]
    # A GIF counts in steps of 10 ms, so some pictures stay longer than others. Browsers slow down
    # those that stay for less than 20 ms.
    ends = []
    for ms, _ in shown[1:]:
        ends.append(max(round((ms - shown[0][0]) / 10), ends[-1] + 2 if ends else 2))
    ends.append(ends[-1] + 3)
    durations = [10 * (end - start) for start, end in zip([0, *ends], ends)]
    frames[0].save(name, save_all=True, append_images=frames[1:], duration=durations, loop=0, optimize=False, disposal=1)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("name", type=Path)
    parser.add_argument("--script")
    parser.add_argument("--at", type=float, default=0)
    parser.add_argument("--seconds", type=float, default=0)
    parser.add_argument("--stay", action="store_true", help="don't restart the box after a script")
    arguments = parser.parse_args()

    box = connect(5)
    steps = []
    if arguments.script:
        box.write(b"nosave\n")
        steps = read_script(arguments.script)
    shown = pictures(record(box, steps, arguments.at, arguments.seconds))
    if arguments.script and not arguments.stay:
        box.write(b"restart\n")
        time.sleep(0.2)
    box.close()

    if arguments.name.suffix == ".gif" and len(shown) > 1:
        save_animation(arguments.name, shown)
    else:
        picture = shown[-1][1]
        picture.quantize(256, dither=Image.Dither.NONE).save(arguments.name, optimize=True)
    print(f"{arguments.name}: {len(shown)} pictures in {(shown[-1][0] - shown[0][0]) / 1000:.1f} s, {arguments.name.stat().st_size // 1024} KB")


if __name__ == "__main__":
    main()
