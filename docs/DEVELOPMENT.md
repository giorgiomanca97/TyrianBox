# Development

How to build and test TyrianBox, and what to look out for. [Architecture](ARCHITECTURE.md) explains how it works.

- [What is where](#what-is-where)
- [Building](#building)
- [Testing on the PC](#testing-on-the-pc)
- [Talking to the box](#talking-to-the-box)
- [Taking care of the board](#taking-care-of-the-board)
- [Changing the code](#changing-the-code)
- [What has been tested](#what-has-been-tested)
- [What is left to do](#what-is-left-to-do)

## What is where

| Folder | |
|---|---|
| `TyrianBox.ino` | the Arduino sketch. The repository is the sketch's folder, so it must stay named `TyrianBox` |
| `src/game` | the game, OpenTyrian2000 with a few edits |
| `src/platform` | what the game runs on |
| `tools` | scripts that talk to the board, and `FlashSetup`, which prepares its flash |
| `tools/host` | runs the port on a PC, with all the tests |
| `tools/pc-reference` | builds the original game, to compare the port with |
| `docs` | this documentation |
| `build`, `data` | results and the game data. Git ignores both |

`.vscode/c_cpp_properties.json` only tells VS Code where the Arduino files are, so that it can check the code. It names the version of the Arduino core (4.6.0) and each library in use, so update it when either changes.

## Building

The Arduino IDE is enough, as described in the [README](../README.md#getting-started). From PowerShell, use the `arduino-cli` that comes with it:

```powershell
& "$env:ProgramFiles\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" compile -b arduino:mbed_giga:giga .
```

## Testing on the PC

Nearly everything can be tested without the board. The PC runs the same code with a simulated clock, so minutes of playing take seconds. Every access to memory is checked.

This needs Linux, or WSL on Windows:

```bash
sudo apt install build-essential git pkg-config python3 libsdl2-dev
bash tools/pc-reference/run.sh
```

The second line downloads and builds the original game, downloads the game data if it is missing, and saves pictures of the original's demo in `build/pc-reference/frames`. It takes about a minute.

The commands below are for PowerShell. On Linux, leave out `wsl`.

| Command | What it does |
|---|---|
| `wsl bash tools/host/compare.sh one-player two-player none` | plays the same button presses in the original and in the port, and compares every picture and the sound. `none` lets the demos run |
| `wsl bash tools/host/play.sh touch touch-pause` | plays scripts and saves the screen as PNG files in `build/host/play` |
| `wsl env SMOOTH=2 bash tools/host/play.sh touch` | the same as on the box, with pictures between the steps, and checks them |
| `wsl python3 tools/host/mash.py` | plays many games with random buttons and fingers, and looks for crashes |
| `wsl bash tools/host/soak.sh 1 24` | runs 1 and 24 simulated hours without anybody playing. Memory and saves must not grow. The 24 hours take about 10 minutes |

The scripts are in `tools/host/scripts`, and the top of `tools/host/script.h` explains how to write one. There is one for each feature, such as `touch-arrows` or `touch-rings`. Each tool explains its other settings at the top of its file.

**Run `compare.sh` and `mash.py` after every change to the game.** `compare.sh` must report that 0 pictures differ. If a change to the port is deliberate, such as removing a line from a menu, make the same change to the copy of the original in `compare.sh`.

Good to know:

- Use the data from the link in the README. At least one other copy on the internet lacks the ending, `tyrend.anm`.
- In a script, lift every finger at the end (`touch up`). On the box, a simulated finger that stays down blocks the real ones.
- `mash.py` ignores one known case, which is in the original too: a weapon pattern counts one step too far, but stays inside its own record.
- `wsl bash -c '...$variable...'` loses the variables. Put loops in a script file.

## Talking to the box

Close the Arduino Serial Monitor first, because only one program can use the port.

| Command | What it does |
|---|---|
| `uv run tools/box.py` | prints the box's log for a minute |
| `uv run tools/box.py --seconds 10 stats` | shows speed, memory, sound, crashes, and how long nobody has played |
| `uv run tools/box.py clock` | sets the box's clock |
| `uv run tools/box.py --script tools/host/scripts/touch.txt` | plays a script on the box |
| `uv run tools/read-frame.py` | saves what the box shows in `build/frames`, and checks that the panel's picture is right. The game stands still for about 4 seconds meanwhile |
| `uv run tools/record.py --seconds 6 now.gif` | records what the box shows while it runs at full speed. See [below](#recording-pictures) |
| `uv run tools/watch.py --hours 24` | compares every picture of the demos with the PC's, for as long as you like. See the top of the file |

All commands that the box understands are listed at the top of `src/platform/giga.cpp`. Some of them:

- `profile 1`, then `profile 0`, prints how long each kind of drawing took.
- `crash`, `hang` and `cut` test whether the box recovers.
- `nosave` keeps the box from writing any saved game or setting until it restarts. Use it before a script that plays a level, because that would replace the save "LAST LEVEL".
- `panel 0` uses Arduino's slower refresh rate until `panel 1` or a power cut.

If the box restarted by itself, `stats` shows the code and the address of the last crash. Look the address up in the `.elf` file of the same build.

### Recording pictures

`read-frame.py` stops the game while it sends a picture. `record.py` doesn't: the box keeps the pictures in its free memory and sends them afterwards.

```powershell
uv run tools/record.py now.png                                          # one picture
uv run tools/record.py --script play.txt --at 40 --seconds 6 level.gif  # plays a script and records a part of it
```

- About 10 seconds of a level fit at the detail level High, about 4 at Wild. There, see-through clouds and moving shadows change nearly every pixel, which can't be packed as well (`pack.h`).
- A GIF gets the game's own pictures, 35 per second. The ones in between are left out, because a GIF can't show 70.
- Recording takes 10 to 17% of the processor's time, which the CPU figure in the picture includes. A single picture shows the figure from before.
- After a script, the box restarts, so that settings the script changed are gone.

All pictures in this documentation were made this way.

## Taking care of the board

Software can be replaced, the board can't.

- **Test on the PC first and upload rarely.** Each upload erases a part of the chip's own flash. From memory, not checked: it is rated for about 10,000 erases.
- **Write files to the QSPI flash in one go**, and only if they changed. `save_open()` and `save_close()` do that for saves.
- **Setting up the flash again erases it.** `copy-data.py --format` removes the game data and all saved games.
- **Read [Wiring](WIRING.md) before you connect anything**, above all to the audio jack.
- **Don't use WiFi without its antenna.** TyrianBox never switches it on.

## Changing the code

- Keep edits in `src/game` few and small, and mark each with a comment that contains `TyrianBox`. That keeps it easy to compare with the original.
- What depends on the machine belongs in `src/platform`, behind `platform.h`.
- Anything new that is drawn in a level must be noted with `note()`, see [Architecture](ARCHITECTURE.md#time-game-speed-and-smooth-motion).
- Don't add includes or other code only to please an editor.
- Keep the licence headers in the game's files.
- Never add the game data to the repository.

## What has been tested

- **Same pictures as the original:** about 30,000 in a row on the PC, with one player, with two players, and in the demos. On the box, the demos matched as well.
- **Running for a long time:** the box played its demos for more than 6 hours without a restart. In simulation, it ran for 24 hours, and past the moment after 49.7 days when its clock starts again at 0.
- **Real players:** picture, sound and touch controls, including saving and loading a game.

Not tried yet:

- real sticks and buttons
- pulling the plug during a save
- how much current the box needs

One crash was never explained. The box once crashed about a second after a new version was installed, while it returned memory (`ea_free()`), and restarted by itself. It has not happened again, and a search with memory checks on the PC found nothing.

After a program closes the USB port in the middle of a picture from `read-frame.py`, the box may stop answering over USB until it restarts. The game should go on, because it doesn't depend on USB.

## What is left to do

- Connect sticks and buttons, check their directions, and play a level with two players.
- Pull the plug during a save, and measure the current.
- Build a case. Arduino links a printable enclosure for this board and shield, which could be a start.

Ideas for later: a light sensor that dims the screen, a motion sensor that wakes it, a knob for the volume, or an RFID tag as the coin.
