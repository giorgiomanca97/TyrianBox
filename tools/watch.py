# /// script
# dependencies = ["pyserial"]
# ///
"""Watches the box while it runs unattended, for the 24-hour test.

    wsl bash -c "DEMO_SEED=7 HASHES=- bash tools/host/soak.sh 25"      (about 10 minutes)
    uv run tools/watch.py --hours 24 --pc build/soak/25/log.txt

The box plays its five demos again and again. Every frame it draws is compared with what the PC
drew at the same point, because a demo can go differently in each round. Every ten minutes the box
reports its speed, memory, sound and crashes. The summary
goes to build/watch.log. Don't press any buttons meanwhile, and keep the PC awake.
"""

import argparse
import re
import time
import zlib
from pathlib import Path

import serial
from serial.tools import list_ports

ROOT = Path(__file__).resolve().parent.parent
FRAME = re.compile(rb"frame \d+ \w{8} (\w{8})")
LOADED = re.compile(rb"loaded demo '(.+?)'")


class Demos:
    """Turns the checksums of a demo's frames into one."""

    def __init__(self, done):
        self.name, self.frames, self.sum, self.done = None, 0, 0, done

    def line(self, text: bytes) -> None:
        if match := LOADED.search(text):
            self.finish()
            self.name, self.frames, self.sum = match[1].decode(), 0, 0
        elif self.name and (match := FRAME.search(text)):
            self.sum = zlib.crc32(match[1], self.sum)
            self.frames += 1

    def finish(self) -> None:
        if self.name:
            self.done(self.name, self.frames, self.sum)
        self.name = None


def connect() -> serial.Serial:
    while True:
        try:
            for port in list_ports.comports():
                if port.vid == 0x2341:
                    return serial.Serial(port.device, 115200, timeout=0.1)
        except serial.SerialException:
            pass
        time.sleep(0.2)


parser = argparse.ArgumentParser()
parser.add_argument("--hours", type=float, default=24)
parser.add_argument("--pc", default="build/soak/25/log.txt", help="the PC's checksums")
arguments = parser.parse_args()

expected: list[tuple[str, int, int]] = []
reader = Demos(lambda *demo: expected.append(demo))
with open(ROOT / arguments.pc, "rb") as file:
    for line in file:
        reader.line(line)
# The last one was cut short, so it isn't counted

log = open(ROOT / "build/watch.log", "a", encoding="utf-8")
start = time.monotonic()


def say(text: str) -> None:
    hours = (time.monotonic() - start) / 3600
    print(f"{hours:7.3f} h  {text}", file=log, flush=True)
    print(f"{hours:7.3f} h  {text}", flush=True)


right = wrong = restarts = shown = 0


def demo_done(name: str, frames: int, total: int) -> None:
    global right, wrong, shown
    shown += 1
    if shown > len(expected):
        say(f"{name}: {frames} frames, nothing to compare with")
    elif expected[shown - 1] == (name, frames, total):
        right += 1
    else:
        wrong += 1
        say(f"{name}: DIFFERENT, {frames} frames, checksum {total:08x}, expected {expected[shown - 1]}")


say(f"watching for {arguments.hours} hours, {len(expected)} demos to compare with")
box = connect()
box.write(b"restart\n")
demos = Demos(demo_done)
pending = b""
next_stats = start + 60
hashing = False
while time.monotonic() - start < arguments.hours * 3600:
    try:
        pending += box.read(4096)
        if time.monotonic() > next_stats:
            box.write(b"stats\n")
            next_stats += 600
            say(f"demos so far: {right} exactly like the PC, {wrong} different, {restarts} restarts")
    except serial.SerialException:
        restarts += 1
        say("the box restarted or was unplugged")
        box.close()
        box = connect()
        demos.name, hashing, pending, shown = None, False, b"", 0
        continue
    if not hashing:
        box.write(b"hash 7\n")
        hashing = True
    *lines, pending = pending.split(b"\n")
    for line in lines:
        demos.line(line)
        if not line.startswith((b"frame", b"loaded")) and line.strip():
            say("box: " + line.decode("utf-8", "replace").strip())
say(f"finished: {right} demos exactly like the PC, {wrong} different, {restarts} restarts (the first is intended)")
