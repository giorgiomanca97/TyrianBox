# TyrianBox

**Tyrian 2000 in a small box of its own.** The classic DOS shoot 'em up runs on an Arduino GIGA R1 WiFi with the GIGA Display Shield. No PC needed: plug it in and play.

<p align="center">
  <img src="docs/images/one-player.gif" width="800" alt="A ship flies over a river and shoots at green and grey aircraft. Touch buttons for the weapons are to the right of the picture.">
</p>

<p align="center"><em>One thumb steers, the other one fires. The white rings show where the fingers are.<br>All pictures on this page were recorded on the box itself.</em></p>

## What it does

- **The whole game.** All five episodes, the arcade modes, two players on one box, saved games, the jukebox, the secret modes and the hidden Destruct minigame. Only the network game is left out.
- **True to the original.** In the comparison tests, it draws exactly the same pictures as the PC version it is based on, [OpenTyrian2000](https://github.com/KScl/opentyrian2000).
- **Smoother than the original.** The game moves in 35 steps per second. The box can draw another picture between two steps, which makes about 70 per second. You can switch that off.
- **Touch, sticks or both.** One player can do everything on the touch screen. A second one needs a stick. In all, two sticks and ten buttons can be connected.
- **Music and sound effects** through the board's audio jack, with powered speakers.
- **Made to be left on.** It plays its demos when nobody is there, dims the screen, and restarts itself if something goes wrong. To switch it off, unplug it.

<p align="center">
  <img src="docs/images/two-players.gif" width="800" alt="Two ships fly over a rocky landscape and shoot at blue walkers">
</p>

<p align="center"><em>Two players: one with fingers, one with a stick.</em></p>

<table>
  <tr>
    <td width="50%" align="center"><img src="docs/images/level.png" alt="A ship fights between rocks in the sea, with bullets everywhere and a large explosion"><br>One of the demos</td>
    <td width="50%" align="center"><img src="docs/images/title.png" alt="Title screen with the menu, and arrows, OK and BACK next to it"><br>Title screen</td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/images/shop.png" alt="The shop, with four front guns to choose from"><br>The shop</td>
    <td width="50%" align="center"><img src="docs/images/settings.png" alt="The Graphics page with a list of six detail levels"><br>All six detail levels, including the hidden ones</td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/images/destruct.png" alt="Two tanks shoot at each other across hills and buildings"><br>Destruct, the hidden minigame</td>
    <td width="50%" align="center"><img src="docs/images/keyboard.png" alt="On-screen keyboard to the right of the title screen"><br>The keyboard for names and secret words</td>
  </tr>
</table>

## What you need

- An [Arduino GIGA R1 WiFi](https://docs.arduino.cc/hardware/giga-r1-wifi/) and a [GIGA Display Shield](https://docs.arduino.cc/hardware/giga-display-shield/)
- A USB-C cable and a PC with the [Arduino IDE](https://www.arduino.cc/en/software) and [uv](https://docs.astral.sh/uv/)
- Optional: powered speakers, sticks and buttons

> [!WARNING]
> The board has no amplifier. Never connect a bare speaker or headphones to its audio jack, and never put 5 V on a pin. [Wiring](docs/WIRING.md) explains what is safe.

## Getting started

1. **Prepare the Arduino IDE.** Install **Arduino Mbed OS Giga Boards** from the Boards Manager (tested with 4.6.0). No other libraries are needed.
2. **Get the game data.** It is freeware, but not included here. Download [tyrian2000.zip](https://www.camanis.net/tyrian/tyrian2000.zip) and unpack it into a folder named `data` in this repository, so that `data/tyrian2000/tyrian1.lvl` exists.
3. **Copy the data to the board.** This is only needed once. It erases the board's QSPI flash, except for the WiFi firmware in the first 1 MB.
   - Open `tools/FlashSetup/FlashSetup.ino`, choose **Arduino Giga R1** and the **Main Core**, and press **Upload**.
   - Run `uv run tools/copy-data.py --format` in this folder. It copies the files and checks every one.
4. **Install the game.** Open `TyrianBox.ino` and press **Upload**. The folder must be named `TyrianBox`.

The game starts by itself. To update the game, repeat only step 4: your saved games stay.

## Playing

In menus, use the arrows, OK and BACK, or tap a line directly. In a level, drag one thumb anywhere on the picture to steer, and fire with the other one at the right.

[How to play](docs/PLAYING.md) has the rest: all buttons, two players, sticks, the settings and the secrets.

## Documentation

| | |
|---|---|
| [How to play](docs/PLAYING.md) | Controls, settings, and where the hidden features are |
| [Wiring](docs/WIRING.md) | Connecting sticks, buttons, sound and power |
| [Architecture](docs/ARCHITECTURE.md) | How the port works, and why it is built this way |
| [Hardware notes](docs/HARDWARE.md) | What we learned about the GIGA and its display, useful for other projects too |
| [Development](docs/DEVELOPMENT.md) | Building, testing, and what is still to do |

## Disclaimer

This is a hobby project, provided as it is and without any warranty. You build, wire and install it **at your own risk**. The authors are not responsible for any damage to your board, display, speakers or other equipment, for lost data, or for any other harm that comes from using this project or following its instructions.

Two things to know before you start: the software runs the display at a higher refresh rate than Arduino's own settings (69.6 instead of 50.9 Hz, see [Hardware notes](docs/HARDWARE.md#display)), and wrong wiring can destroy the board.

The [licence](LICENSE) says the same in legal terms, in sections 15 and 16.

## Credits and licence

- **Tyrian** was made by Eclipse Software and published by Epic MegaGames in 1995. Tyrian 2000 followed in 1999, from XSIV Games. The game data is freeware by its original authors.
- **OpenTyrian** and **[OpenTyrian2000](https://github.com/KScl/opentyrian2000)** turned it into the open-source game that this port is based on. Its code is in `src/game`, under GPL-2.0 or later.
- **TyrianBox** is licensed under GPL-3.0, see [LICENSE](LICENSE).
