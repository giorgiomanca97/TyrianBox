# /// script
# dependencies = ["pyserial"]
# ///
"""Copies the Tyrian 2000 data to the GIGA's flash and checks every file.

    uv run tools/copy-data.py [--format] [port]

Upload tools/FlashSetup/FlashSetup.ino to the board first. The first time, add
--format, which creates the data and saves partitions and ERASES what they hold.
Files that are already on the board and correct are skipped. The files come from
data/tyrian2000, which tools/pc-reference/run.sh downloads.
"""

import argparse
import sys
import time
import zlib
from pathlib import Path

import serial
from serial.tools import list_ports

DATA = Path(__file__).resolve().parent.parent / "data" / "tyrian2000"

# DOS programs, icons and other files that OpenTyrian2000 never opens.
UNUSED_TYPES = {".exe", ".ico", ".ovl", ".pif"}
UNUSED = {"estpa.shp", "loudness.awe", "readme.txt", "setup.box", "shipedit.pcx", "user1.shp", "user2.shp"}


def connect(port: str | None) -> serial.Serial:
    """Waits up to 15 seconds, because the board disappears while it restarts."""
    for _ in range(30):
        name = port or next((p.device for p in list_ports.comports() if p.vid == 0x2341), None)
        if name:
            try:
                link = serial.Serial(name, 115200, timeout=60)
                link.dtr = True
                time.sleep(0.5)
                link.reset_input_buffer()
                return link
            except serial.SerialException:
                pass
        time.sleep(0.5)
    sys.exit("Can't open the board's serial port. Is it plugged in, and the Serial Monitor closed?")


def answer(link: serial.Serial) -> str:
    line = link.readline().decode("latin1").strip()
    if not line:
        sys.exit("The board stopped answering. Is FlashSetup.ino running on it?")
    if line.lstrip("!").startswith("error"):
        sys.exit(f"The board reports: {line}")
    return line


def ask(link: serial.Serial, command: str) -> list[str]:
    link.write(command.encode() + b"\n")
    lines = []
    while (line := answer(link)) != "ok":
        lines.append(line)
    return lines


def files_on_board(link: serial.Serial) -> dict[str, tuple[int, int]]:
    found = {}
    for line in ask(link, "list"):
        _, size, crc, name = line.split(" ", 3)
        found[name] = (int(size), int(crc, 16))
    return found


def send(link: serial.Serial, name: str, content: bytes) -> None:
    link.write(f"put {len(content)} {zlib.crc32(content):08x} {name}\n".encode())
    if answer(link) != "send":
        sys.exit(f"Unexpected answer while sending {name}")
    for start in range(0, len(content), 4096):
        link.write(content[start : start + 4096])
        if (reply := link.read(1)) != b".":
            sys.exit(f"The board reports: {(reply + link.readline()).decode('latin1').strip() or 'nothing'}")
    if answer(link) != "ok":
        sys.exit(f"Unexpected answer after sending {name}")


parser = argparse.ArgumentParser()
parser.add_argument("--format", action="store_true", help="create the partitions, erasing the data and the saves")
parser.add_argument("port", nargs="?")
options = parser.parse_args()

if not (DATA / "tyrian1.lvl").exists():
    sys.exit(f"No game data in {DATA}. Run tools/pc-reference/run.sh first, which downloads it.")
files = {
    path.name: path.read_bytes()
    for path in sorted(DATA.iterdir())
    if path.suffix not in UNUSED_TYPES and path.name not in UNUSED
}
wanted = {name: (len(content), zlib.crc32(content)) for name, content in files.items()}

link = connect(options.port)
if options.format:
    print("Creating and formatting the partitions...")
    ask(link, "format")
status = ask(link, "info")
print("\n".join(status))
if "data: not ready" in status or "saves: not ready" in status:
    sys.exit("The partitions aren't there yet. Run this again with --format.")

present = files_on_board(link)
missing = [name for name in files if present.get(name) != wanted[name]]
total = sum(len(files[name]) for name in missing)
print(f"Copying {len(missing)} of {len(files)} files, {total / 2**20:.1f} MB")
started = time.monotonic()
for name in missing:
    send(link, name, files[name])
if missing:
    seconds = time.monotonic() - started
    print(f"Copied in {seconds:.0f} s, {total / 1024 / seconds:.0f} KB/s")

print("Restarting the board and checking everything again...")
link.write(b"restart\n")
time.sleep(1)
link.close()
time.sleep(2)
link = connect(options.port)
present = files_on_board(link)
wrong = [name for name in files if present.get(name) != wanted[name]]
extra = sorted(set(present) - set(files))
print("\n".join(ask(link, "info")))
link.close()
if extra:
    print("Other files on the board:", ", ".join(extra))
if wrong:
    sys.exit("Missing or different: " + ", ".join(wrong))
print(f"All {len(files)} files on the board match the PC")
