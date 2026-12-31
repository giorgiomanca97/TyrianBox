# TyrianBox

Tyrian 2000 on an Arduino GIGA R1 WiFi with the GIGA Display Shield. The game is OpenTyrian2000 over a small SDL replacement. First release: everything works on the box with touch controls. Sticks and buttons are written, but untested on hardware.

This is the only file written for AI agents. Keep it short, and put what people need to know in `docs/`, in plain language.

## Read when needed

- `docs/ARCHITECTURE.md`: how it works and why. Read it before changing drawing, timing, memory, sound or controls.
- `docs/DEVELOPMENT.md`: building, all tests, box commands, what is left to do.
- `docs/HARDWARE.md`: facts about the board that Arduino doesn't document.
- `docs/WIRING.md`, `docs/PLAYING.md`: connections and the player's manual. Update them when pins, buttons or menus change.

## Working with the user

- When the user asks a question, answer it before doing anything else, and don't start work that they didn't ask for.
- Commit or push only when asked.
- Verify before you claim something. Say what was tested on the PC, what on the box, and what not at all.
- After a change that can be seen or heard, ask the user what they see and hear.

## Protect the board

It can't be replaced.

- Test on the PC first. Ask before every upload, because each one wears out the chip's flash.
- Ask before anything that repartitions or formats the QSPI flash, or that uses pins or connectors in a new way.
- Never transmit over WiFi: the antenna isn't fitted. Don't overclock or change the bootloader.
- Before you restart the box, send it input or read its picture, check with `stats` that nobody is playing. Send `nosave` before tests that start levels or change settings, and `restart` afterwards. Otherwise they overwrite the user's saves.
- Write files to the QSPI flash in one call, and only when they changed.

## Code

- `src/game/`: as few edits as possible, each marked with a `TyrianBox` comment. Keep the licence headers.
- `src/platform/`: `platform.h` is the interface, `giga.cpp` the board, `sdl.c` SDL, touch and keyboard. `tools/host/host.c` is the PC version, so a change to `platform.h` needs both.
- New drawing in a level must be noted with `note()` (`between.c`), otherwise it flickers.
- Two sticks and ten buttons must stay supported next to touch. Steering must never fire.
- No includes or other code that is only there for an editor or IDE.
- Never add the game data (`data/`) to the repository. The folder must stay named `TyrianBox`.

## Check every change

In PowerShell, from the repository:

```powershell
# Must report 0 differing frames
wsl bash tools/host/compare.sh one-player two-player none
# Random games, must report 0 with problems
wsl python3 tools/host/mash.py
# Pictures between steps. Add the scripts of tools/host/scripts that fit the change
wsl env SMOOTH=2 bash tools/host/play.sh touch touch-fire touch-pause
# The build for the board
& "$env:ProgramFiles\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" compile -b arduino:mbed_giga:giga .
# Read-only look at the box
uv run tools/box.py --seconds 10 stats
```

Put loops for WSL in a script file: `wsl bash -c '...$variable...'` loses the variables.
