# /// script
# dependencies = ["pyserial", "pillow"]
# ///
"""Fetches the current frame from the GIGA and saves it as PNG files in build/frames.

    uv run tools/read-frame.py [port]

frame.png is the game's 320x200 picture and panel.png is what the display shows.
It also checks that the picture in the second is exactly the first, doubled and rotated.
The on-screen keyboard is drawn outside the picture, so it isn't checked.
Close the Arduino Serial Monitor first, because only one program can use the port.
"""

import struct
import sys
import zlib
from pathlib import Path

import serial
from PIL import Image
from serial.tools import list_ports

GAME = (320, 200)
PANEL = (480, 800)
MAGIC = b"TBXFRAME"


def find_port() -> str:
    for port in list_ports.comports():
        if port.vid == 0x2341:  # Arduino
            return port.device
    sys.exit("No Arduino found. Is it plugged in?")


def read_exactly(link: serial.Serial, size: int) -> bytes:
    data = link.read(size)
    if len(data) != size:
        sys.exit(f"The board sent {len(data)} of {size} bytes")
    return data


def fetch(port: str) -> tuple[bytes, bytes, bytes]:
    with serial.Serial(port, 115200, timeout=10) as link:
        link.dtr = True
        link.reset_input_buffer()
        link.write(b"dump\n")
        if not link.read_until(MAGIC).endswith(MAGIC):
            sys.exit("The board didn't answer. Is TyrianBox running on it?")
        sizes = struct.unpack("<3I", read_exactly(link, 12))
        if sizes != (GAME[0] * GAME[1], 512, PANEL[0] * PANEL[1] * 2):
            sys.exit(f"Unexpected sizes: {sizes}")
        payload = read_exactly(link, sum(sizes))
        (checksum,) = struct.unpack("<I", read_exactly(link, 4))
    if zlib.crc32(payload) != checksum:
        sys.exit("Checksum mismatch: some bytes were lost")
    first, second = sizes[0], sizes[0] + sizes[1]
    return payload[:first], payload[first:second], payload[second:]


def from_rgb565(data: bytes) -> bytes:
    pixels = bytearray()
    for (c,) in struct.iter_unpack("<H", data):
        pixels += bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31))
    return bytes(pixels)


def doubled(frame: Image.Image, turn: Image.Transpose) -> Image.Image:
    return frame.convert("RGB").resize((GAME[0] * 2, GAME[1] * 2), Image.Resampling.NEAREST).transpose(turn)


frame_data, palette, panel_data = fetch(sys.argv[1] if len(sys.argv) > 1 else find_port())
frame = Image.frombytes("P", GAME, frame_data)
frame.putpalette(from_rgb565(palette))
panel = Image.frombytes("RGB", PANEL, from_rgb565(panel_data))

folder = Path(__file__).resolve().parent.parent / "build" / "frames"
folder.mkdir(parents=True, exist_ok=True)
frame.save(folder / "frame.png")
panel.save(folder / "panel.png")
print(f"Saved frame.png and panel.png in {folder}")

turns = {"clockwise": Image.Transpose.ROTATE_270, "anticlockwise": Image.Transpose.ROTATE_90}
# The picture is in the middle, or at the player's left edge if the touch buttons are shown
places = [(name, turn, top) for name, turn in turns.items() for top in (0, 80, 160)]
for name, turn, top in places:
    if panel.crop((40, top, 40 + 2 * GAME[1], top + 2 * GAME[0])).tobytes() == doubled(frame, turn).tobytes():
        print(f"The panel shows the frame correctly, doubled and turned {name}, from line {top}")
        break
else:
    sys.exit("The panel does NOT match the frame")
