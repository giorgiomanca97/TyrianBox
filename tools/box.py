# /// script
# dependencies = ["pyserial"]
# ///
"""Talks to the TyrianBox over USB: prints its log, sends commands and plays button scripts.

    uv run tools/box.py                                 print the log for a minute
    uv run tools/box.py --seconds 10 stats              send a command first
    uv run tools/box.py clock                           set the box's clock to the PC's time
    uv run tools/box.py --script tools/host/scripts/one-player.txt --seconds 90

The commands are listed at the top of src/platform/giga.cpp. The port is found by its USB ID.
"""

import argparse
import sys
import time

import serial
from serial.tools import list_ports


KEYS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-!"  # the on-screen keyboard, four per row


def connect(patience: float) -> serial.Serial:
    """Opens the port, and waits for it if the box is restarting."""
    give_up = time.monotonic() + patience
    while True:
        try:
            for port in list_ports.comports():
                if port.vid == 0x2341:
                    return serial.Serial(port.device, 115200, timeout=0.02)
        except serial.SerialException:
            pass
        if time.monotonic() > give_up:
            sys.exit("No Arduino found. Is it plugged in, and the Serial Monitor closed?")
        time.sleep(0.1)


def read_script(name: str) -> list[tuple[int, str]]:
    """The same format as in tools/host/script.h."""
    steps, now = [], 0
    for line in open(name):
        words = line.split()
        if len(words) != 4 or words[0].startswith("#"):
            continue
        when, player, what, value = words
        now = now + int(when[1:]) if when.startswith("+") else int(when)
        if what in ("touch", "press"):  # a finger on the panel
            steps.append((now, f"touch {player} {value.replace(',', ' ') if ',' in value else '-1 -1'}"))
            if what == "press":
                steps.append((now + 80, f"touch {player} -1 -1"))
            continue
        if what == "type":
            position = 0
            for character in value:
                target = KEYS.index(character)
                down = (target // 4 - position // 4 + 5) % 10 - 5
                right = target % 4 - position % 4
                position = target
                for button in (["down" if down > 0 else "up"] * abs(down) +
                               ["right" if right > 0 else "left"] * abs(right) + ["fire"]):
                    steps += [(now, f"set {player} {button} 1"), (now + 100, f"set {player} {button} 0")]
                    now += 400 if button == "fire" else 200
            continue
        steps.append((now, f"set {player} {what} {1 if value == 'tap' else value}"))
        if value == "tap":
            steps.append((now + 100, f"set {player} {what} 0"))
    return sorted(steps, key=lambda step: step[0])


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--script")
    parser.add_argument("--log", help="also write the log to this file, with the time in seconds")
    parser.add_argument("--every", type=float, help="repeat the command after this many seconds")
    parser.add_argument("command", nargs="*")
    arguments = parser.parse_args()

    commands = [" ".join(arguments.command)] if arguments.command else []
    if commands == ["clock"]:
        commands = [f"clock {int(time.time()) + time.localtime().tm_gmtoff}"]
    steps = read_script(arguments.script) if arguments.script else []
    log = open(arguments.log, "a", encoding="utf-8") if arguments.log else None

    box = connect(5)
    start = time.monotonic()
    next_command = start
    pending = b""
    while (elapsed := time.monotonic() - start) < arguments.seconds:
        try:
            if commands and time.monotonic() >= next_command:
                for command in commands:
                    box.write(command.encode() + b"\n")
                next_command = time.monotonic() + (arguments.every or 1e9)
            while steps and steps[0][0] <= elapsed * 1000:
                box.write(steps.pop(0)[1].encode() + b"\n")
            pending += box.read(4096)
        except serial.SerialException:
            print("--- the box restarted", flush=True)
            box.close()
            box = connect(60)
        *lines, pending = pending.split(b"\n")
        for line in lines:
            text = line.decode("utf-8", "replace").rstrip()
            if log:
                log.write(f"{elapsed:.1f} {text}\n")
                log.flush()
            else:
                print(text, flush=True)


if __name__ == "__main__":
    main()
