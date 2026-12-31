"""Looks for crashes: plays many games at once on the PC build with random button presses.

    wsl python3 tools/host/mash.py [seconds] [first seed]

Half of the games start a random episode, with the game's own cheats on so that they get far.
The build checks every memory access. Failures stay in build/mash, with the script that caused them.
"""

import os
import random
import shutil
import subprocess
import sys
import time
from pathlib import Path

root = Path(__file__).resolve().parents[2]
work = root / "build" / "mash"
seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 50
seed = int(sys.argv[2]) if len(sys.argv) > 2 else 0
JOBS = 16
# In the original too: a weapon pattern counts to 9 instead of 8. It still reads inside its own record.
KNOWN = "src/game/shots.c:"
BUTTONS = {"fire": 14, "change": 3, "left_sidekick": 2, "right_sidekick": 2, "menu": 1, "pause": 1,
           "up": 6, "down": 8, "left": 4, "right": 4}


def make_script(r: random.Random, episode_game: bool) -> str:
    steps: list[tuple[int, int, str, int | str]] = []
    fingers = r.random() < 0.6  # also touches the panel

    def tap(at: int, player: int, what: str, length: int = 100) -> None:
        steps.append((at, player, what, 1))
        steps.append((at + length, player, what, 0))

    now = 14000
    buttons = dict(BUTTONS)
    if episode_game:
        tap(now, 1, "fire")
        now += 2500
        for _ in range(r.choice([0, 0, 0, 1, 3])):  # full game, arcade, two players
            tap(now, 1, "down")
            now += 400
        tap(now, 1, "fire")
        now += 1500
        for _ in range(r.randrange(5)):
            tap(now, 1, "down")
            now += 400
        tap(now, 1, "fire")
        now += 1500
        tap(now, 1, "fire")
        now += 1500
        buttons |= {"change": 1, "menu": 0, "pause": 0}
    while now < 5_000_000:
        player = r.choice([1, 1, 1, 2])
        kind = r.random()
        if kind < 0.15:
            steps.append((now, player, r.choice("xy"), r.choice([0, r.randint(-32767, 32767)])))
        elif kind < 0.17:
            tap(now, 1, "left_sidekick", 900)  # the on-screen keyboard
            tap(now, 1, "right_sidekick", 900)
        elif fingers and r.random() < 0.5:
            finger = r.randint(1, 5)
            x, y = r.randrange(800), r.randrange(480)
            steps.append((now, finger, "touch", f"{x},{y}"))
            length = r.choice([20, 60, 100, 500, 2000])
            for at in range(now + 30, now + length, 30):
                x, y = min(max(0, x + r.randint(-40, 40)), 799), min(max(0, y + r.randint(-40, 40)), 479)
                steps.append((at, finger, "touch", f"{x},{y}"))
            steps.append((now + length, finger, "touch", "up"))
        else:
            what = r.choices(list(buttons), buttons.values())[0]
            tap(now, player, what, r.choice([60, 100, 100, 300, 1500]))
        now += r.choice([150, 300, 600, 1200])
    steps.sort(key=lambda step: step[0])
    return "".join(f"{a} {b} {c} {d}\n" for a, b, c, d in steps[:39000])


def start(number: int) -> tuple[int, subprocess.Popen]:
    folder = work / str(number)
    folder.mkdir(parents=True, exist_ok=True)
    r = random.Random(number)
    deep = number % 2 == 0
    (folder / "script.txt").write_text(make_script(r, deep))
    settings = {"SAVES": str(folder), "SCRIPT": str(folder / "script.txt"), "SEED": str(number), "END": "5000000",
                "ASAN_OPTIONS": "detect_leaks=0", "UBSAN_OPTIONS": "print_stacktrace=1"}
    if deep:
        settings["CHEAT"] = "1"
        settings["SKIP"] = str(r.choice([20000, 45000, 90000, 1000000]))
    if r.random() < 0.6:  # as with the panel at 69.6 Hz, and any detail level
        settings["SMOOTH"] = str(r.choice([1, 2, 2]))
        config = bytearray((root / "tools/host/settings/tyrian.cfg").read_bytes())
        config[1], config[5] = r.randint(1, 6), r.randint(1, 6)  # game speed, detail level
        (folder / "tyrian.cfg").write_bytes(config)
    log = open(folder / "log.txt", "w")
    options = ["--data=data/tyrian2000", "--no-xmas"] if r.random() < 0.8 else ["--data=data/tyrian2000", "--xmas"]
    return number, subprocess.Popen([work / "tyrianbox", *options], cwd=root, stdout=log, stderr=log,
                                    env=os.environ | settings)


subprocess.run(["bash", "tools/host/run.sh"], cwd=root, env=os.environ | {"BUILD_ONLY": "1"}, check=True)
subprocess.run(["rm", "-rf", work], check=True)
work.mkdir()
shutil.copy(root / "build/host/tyrianbox", work)  # so that a rebuild doesn't disturb this
end = time.monotonic() + seconds
running = [start(seed + i) for i in range(JOBS)]
number, finished, simulated, failures = seed + JOBS, 0, 0.0, []
while running:
    time.sleep(0.05)
    for item in list(running):
        name, process = item
        late = time.monotonic() > end
        if process.poll() is None and not late:
            continue
        running.remove(item)
        if process.poll() is None:
            process.kill()
            process.wait()
        text = (work / str(name) / "log.txt").read_text(errors="replace")
        finished += 1
        problems = [line for line in text.splitlines() if "runtime error" in line and not line.startswith(KNOWN) or "ERROR: AddressSanitizer" in line
                    or line.startswith(("exit 1", "error"))]
        if problems:
            failures.append((name, problems[0]))
        if not late:
            running.append(start(number))
            number += 1
levels = sum(log.read_text(errors="replace").count("tyrian.sav,") for log in work.glob("*/log.txt"))
print(f"{finished} games played, about {levels} levels finished, {len(failures)} with problems")
seen = set()
for name, problem in failures:
    key = problem.split(" on address")[0].split("==")[-1]
    if key not in seen:
        seen.add(key)
        print(f"build/mash/{name}: {problem}")
sys.exit(bool(failures))
