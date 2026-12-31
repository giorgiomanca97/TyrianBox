# Architecture

How TyrianBox works inside, and why it is built this way. For the board itself see [Hardware notes](HARDWARE.md), for building and testing see [Development](DEVELOPMENT.md).

- [Overview](#overview)
- [From the game to the panel](#from-the-game-to-the-panel)
- [Time, game speed and Smooth Motion](#time-game-speed-and-smooth-motion)
- [Threads](#threads)
- [Memory](#memory)
- [Sound](#sound)
- [Controls](#controls)
- [Saving](#saving)
- [Running unattended](#running-unattended)
- [Changes to the original game](#changes-to-the-original-game)
- [Speed](#speed)

## Overview

The idea is to leave the game almost untouched and to replace everything below it. OpenTyrian2000 expects the SDL library, so the port brings a very small SDL of its own, which contains only what the game uses.

```
src/game        OpenTyrian2000, with a few edits marked "TyrianBox"
   |
src/platform    sdl.c        the small SDL, touch buttons, on-screen keyboard
   |            platform.h   everything the game needs from a machine
   |
   +--- giga.cpp             the Arduino GIGA
   +--- tools/host/host.c    a PC, for tests
```

Because of `platform.h`, the same game also runs on a PC with a simulated clock. That is how nearly everything is tested, without wearing out the board.

`src/game` is OpenTyrian2000 at the commit named in `tools/pc-reference/run.sh`. `SDL.h`, `SDL_types.h`, `SDL_endian.h`, `between.c` and `pixels.h` in that folder are new. The Arduino sketch, `TyrianBox.ino`, only calls the two functions that start and run the platform. The build finds the Arduino libraries through `giga.cpp`.

Two earlier ports to the ESP32 solved similar problems and are worth a look: [andyvand/opentyrian2000](https://github.com/andyvand/opentyrian2000) and [jkirsons/OpenTyrian](https://github.com/jkirsons/OpenTyrian).

## From the game to the panel

The game draws pictures of 320 × 200 pixels with one byte per pixel, a number in a palette of 256 colours. The panel has 480 × 800 pixels and is built upright, while the box lies on its side. So every picture has to be turned by 90 degrees, coloured, and doubled in size:

| Step | Who | Time |
|---|---|---|
| Turn the picture | processor, `turn()` | 0.77 ms |
| Look up the colours, double the size | graphics accelerator (DMA2D), `draw()` | 4.5 ms, while the game goes on |
| Show it | display controller (LTDC) | at the next refresh |

The accelerator can't rotate, so the processor has to do that part. It works in blocks that fit its cache, because reading whole columns would constantly push the picture out of the cache. The accelerator can't scale either. The trick is to let it write each pixel as one of 32 bits, which are two of the panel's 16-bit pixels, and to write every line twice.

`platform_show()` returns while the accelerator is still working. It only waits if the picture before isn't on the panel yet.

The accelerator is busy about a third of the time, and there is nothing else for it to do. It can copy, fill, blend and convert true colours, but the game calculates with palette numbers and brightness, pixel by pixel. It also shares the memory with the panel and the processor, so more work for it would slow them down.

**Around the picture** are the touch buttons and the line with the statistics. Redrawing all of that takes about 6 ms, so only the part that changed is drawn.

**Rings around the fingers** (Show Touches) are blended over the finished picture by the accelerator, one after the other. So they can also lie on the buttons, and the game's own picture doesn't change. Beside the picture, `placeRings()` removes the last ones first.

**Pages that stand still** aren't sent again. Some pages of the original, such as High Scores and the help, redraw the same picture up to 67 times per second while they wait for a key. `show_picture()` compares a checksum outside a level, and only shows such a picture when something has changed, a ring has moved, or a second has passed.

## Time, game speed and Smooth Motion

Tyrian doesn't move things continuously. It calculates one step after the other, and everything jumps to its next place. It counts time in units of 14.375 ms, about one refresh of a 70 Hz DOS monitor, and waits a fixed number of them per step:

| Speed | Units per step | Steps per second in the DOS game | On the box |
|---|---|---|---|
| Slug Mode | about 5 | 14.0 | 13.9 |
| Slower | 3 | 23.4 | 23.2 |
| Slow | 2 and 3 in turn | 28.0 | 27.8 |
| Normal | 2 | 35.0 | 34.8 |
| Turbo | 1.4 | 46.7 | about 49 |
| Hyper | doesn't wait | as fast as it could | 69.6 |

The numbers of the DOS game are calculated from the table in its program file and from how it waits for the monitor. They agree with a list by a player in the GOG forum: 14, 23, 29, 35 and 47. In the original, Hyper has no limit. On the box it takes one refresh of the panel per step.

The panel runs at 69.6 Hz, almost exactly the rate of that DOS monitor. So at Normal, every step lasts for two refreshes, and the original shows the same picture twice. **Smooth Motion** uses the second refresh for a new picture:

1. While the game draws a step, `between.c` notes every drawing operation: which sprite, where, and to whom it belongs.
2. It then repeats these operations on a spare picture, with everything halfway between its last place and its new one.
3. The panel shows first that picture, then the game's own.

The ground moves by one pixel per step, so halfway is half a pixel, which is one line of the panel. If there is enough time, the step is repeated twice, once for the panel's even lines and once for the odd ones.

The game's own pictures, its logic and its random numbers don't change. If the box is late, it leaves out pictures in between and never slows the game down. Turbo doesn't fit a whole number of refreshes, so it runs by the clock and has no such pictures.

**Does that add a delay?** No. A picture in between needs the next step, but that one is already there. As in the original, the game reads the controls and calculates the next step right after it has shown the last one, and then waits until it is time to show it. The pictures in between are drawn while it waits. At Normal, measured on the PC with a simulated clock:

| Shown after the controls were read | Smooth Motion off | Smooth Motion on |
|---|---|---|
| Picture in between, with half of the movement | | 13.4 ms |
| The game's own picture | 27.8 ms | 27.8 ms |

So you see the first half of a movement one refresh earlier than without Smooth Motion.

> [!IMPORTANT]
> Anything new that is drawn in a level must also be noted with `note()`, otherwise it flickers. The PC build checks that when it runs with `SMOOTH`, see [Development](DEVELOPMENT.md).

## Threads

Everything runs on the main processor, the Cortex-M7:

| Thread | Does |
|---|---|
| audio | mixes 256 samples whenever half of the sound buffer has been played, 172 times per second |
| touch | reads the touch panel when it signals something new |
| game | the game itself, with a stack of 32 KB |
| main | Arduino's `loop()`: the USB log and commands, 100 times per second, and restarts the box if the game hangs |

Sound has the highest priority. When one thread checks a moment that another one changes, it uses `millisSince()`, which reads that moment before the clock. The other way round, the box could very rarely believe that the game hangs.

The sound is mixed in small blocks. Blocks of more than 256 samples would keep the game waiting for too long at a time and cost pictures.

The second core, a Cortex-M4, stays unused. It has no double-precision unit, which the music synthesiser needs, it would need its own upload, and the main core is only about half busy.

## Memory

The board's 8 MB of SDRAM are large but slow, and the panel and the accelerator use them all the time. What a level reads and writes most is therefore in the chip's fast memories. Arduino leaves most of them unused:

| Memory | Address | Holds |
|---|---|---|
| SDRAM, 8 MB | `0x60000000` | the panel's two pictures, what is drawn around the picture, and the game's data, about 1.8 MB |
| Main RAM, 512 KB | `0x24000000` | the turned picture (125 KB), the tiles of the first background (47 KB), Arduino's heap |
| DTCM, 128 KB | `0x20000000` | after 32 KB for Mbed OS: the picture between two steps and the game's stack |
| D2 SRAM, 288 KB | `0x30000000` | the tiles of the second and third background, and the game's three pictures |
| D3 SRAM, 64 KB | `0x38000000` | the picture between two steps for the panel's odd lines |

The DTCM is the fastest, but the accelerator and the sound's DMA can't reach it.

The original keeps its largest arrays in static memory and puts up to 76 KB on the stack at once. Neither fits here, so these arrays are allocated from the SDRAM instead. The game now needs about 7 KB of its 32 KB of stack. The game's own calls to `malloc()` also use the SDRAM.

## Sound

The game synthesises its AdLib music in software and mixes the sound effects into it, at 44,100 Hz, 16 bits, mono. A timer starts both channels of the chip's digital-to-analog converter for each sample, and DMA feeds them from a buffer with two halves. While one half plays, the audio thread fills the other.

The original converts all sound effects to 44,100 Hz at the start, which takes 3.7 MB. Here they stay in their own format, 8 bits at 11,025 Hz, and the mixer converts them while they play.

Sound takes about 14 to 19% of the processor's time.

## Controls

The game sees two joysticks, a keyboard and a mouse, as on a PC:

- **Sticks and buttons** are the two joysticks. The box finds analog sticks by itself, even if they are plugged in later.
- **A finger on the picture** is the mouse: in menus it points at a line, in a level it moves the ship by the way it goes.
- **Touch buttons** press the keys or joystick buttons that the game already knows. The table `buttons` in `sdl.c` lists them for each screen, and the game chooses the screen with `touch_screen()`.
- **The on-screen keyboard** types capitals, digits and ` .-!`, which is all that the game needs.

Some rules behind the touch controls:

- **Steering never fires.** Good players manage the energy of their generator, so they decide when to shoot.
- **The attack buttons do what the original's joystick buttons can do.** There is no button for the front or the rear gun alone, because the original has none either. That way, one stick and four buttons are enough for everything.
- **Thumbs may rest on the panel.** When a menu opens, a finger that still holds an attack button does nothing until the level goes on, because OK and BACK are at the same place.
- **The arrows only work in menus**, so one that is still held when a level starts can't move the ship. A finger can't slide from an arrow to OK, either.
- **Two sticks and ten buttons stay supported**, next to the touch screen: four buttons for each player, plus menu and pause.

Most of the original's special key combinations have a touch button. Left out are those for developers (debug information, a pause without text, switching off single effects), a player's own ship files, and those that have an equal elsewhere.

Two details to know when changing this: some menus draw nothing until a key is pressed, so `show_picture()` keeps the last picture to draw the keyboard or a button next to it. And menus handle one key at a time, so a combination of keys can arrive in pieces. In a level it works, because typed keys stay down for 200 ms.

## Saving

Saved games and settings are in a LittleFS partition of the QSPI flash, which survives losing power better than FAT. The game data is in a FAT partition that is only read. [Hardware notes](HARDWARE.md#qspi-flash) has the layout.

Flash memory wears out a little with each write, so `save_open()` and `save_close()` collect a file in memory, compare it with the one on the flash, and only write it if something changed, all at once.

The original saves its settings when it quits. The box is simply unplugged, so it saves them when you leave a menu. If a save file is damaged, it is set aside and the game starts with a new one. The original would quit, and the box could never start again.

## Running unattended

- The game's own demos start after 30 seconds on the title screen.
- After five minutes without anybody playing, the backlight goes down to 10%. Auto Dim (`screen_dim`) sets the time.
- If the game shows no sign of life for 20 seconds, the box restarts. If everything is stuck, the hardware watchdog does the same after 30 seconds.
- After more than three crashes in a row, it shows a message and waits for a minute before it tries again.
- The number of crashes and the address of the last one survive a restart, in the chip's backup registers. The command `stats` shows them.
- The Christmas question in December goes away after 30 seconds without an answer.

## Changes to the original game

Every edit in `src/game` is marked with a comment that contains `TyrianBox`. Apart from controls, menus and memory, there are a few corrections:

| Where | Problem in the original |
|---|---|
| Story texts | lines of more than 60 characters wrote past the end of an array |
| Music | one song asks for an instrument that it doesn't have |
| Help texts | one byte too many was read |
| Save file | two values were swapped, so the file changed at every start |
| Timing | got coarser after hours of running |

In the settings file, detail levels and game speeds keep the original's numbers. Only their names and their order in the menus are new (`detailOrder` in `config.c`). The original's pages for the joystick and the keyboard are still in the code, but no menu leads there: the page Input replaces them.

Added to the original: Smooth Motion, the touch controls and their rings, the Input page, the line with the statistics, and the switch for Christmas. The detail level and the game speed can also be changed outside a level, with all their values visible.

The network game isn't included, so the menu Players doesn't list it either.

## Speed

Measured on the box, in the first demo with the detail level Wild:

| | Before Smooth Motion | Now |
|---|---|---|
| New pictures per second | 36.6 | 69.5 |
| Processor busy | 51% | 53% |
| One step of the game | 7.2 ms | 3.4 ms |
| Repeating a step for one picture in between | | 3.2 ms |
| Turning a picture | 1.3 ms | 0.77 ms |
| Mixing 256 samples of sound (5.8 ms) | | 1.05 ms |

What made the difference:

- **Fast memory** for what a level uses most.
- **Several pixels at a time** in the drawing loops that take longest (`pixels.h`), with exactly the same results.
- **Small functions that never become calls**, if they run for every pixel. One that did cost a factor of two to three.

What didn't:

- **Compiler flags.** Arduino compiles for size. `SDL_types.h` sets `O3` for the whole game. Compared with `O2`, sound got 2.5% faster and a step 0.9%, for 47 KB more flash. Link-time optimization and `-O2` for Arduino's own files would each save less than 4% of the synthesiser's work, fast math nothing, and unrolled loops are slower.
- **More work for the graphics accelerator**, for the reasons above.
- **Switching off the monitoring over USB**, which takes less than 2% of the processor's time.

The slowest effect left is Wild's moving shadow: 0.9 ms each time, twice per step. Every pixel depends on the one two to its left, so they can't be calculated together.

`profile` on the box prints how long each kind of drawing takes. Measure before you optimize: good guesses about this were wrong more than once.
