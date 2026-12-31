# Hardware notes

What we learned about the Arduino GIGA R1 WiFi and the GIGA Display Shield while building TyrianBox. Much of it isn't in Arduino's documentation, so it may help other projects too. Everything was tested with one board, version 4.6.0 of the Arduino core, and bootloader version 25, unless it says otherwise.

- [The board at a glance](#the-board-at-a-glance)
- [Display](#display)
- [Backlight](#backlight)
- [SDRAM](#sdram)
- [QSPI flash](#qspi-flash)
- [Audio jack](#audio-jack)
- [Clock and backup registers](#clock-and-backup-registers)

## The board at a glance

| Part | |
|---|---|
| Processor | STM32H747: Cortex-M7 at 480 MHz and Cortex-M4 at 240 MHz |
| Flash in the chip | 2 MB, for the program |
| SDRAM | 8 MB at `0x60000000` |
| QSPI flash | 16 MB, for files |
| Panel | 480 × 800 pixels, built upright, ST7701 controller |
| Touch | GT911, up to five fingers, about 100 times per second |
| Pins | **3.3 V.** Never put 5 V on a pin |

Pins D54 to D75 belong to the camera and the display, and A7 is the microphone of the audio jack.

## Display

**Refresh rate.** Arduino's settings are named "60 Hz", but the panel really refreshes 50.9 times per second: 38 MHz divided by 854 × 874 clocks. TyrianBox changes two values in Arduino's table `envie_known_modes` before it starts the display, 38.9 MHz and 640 clocks per line, which gives **69.6 Hz**.

The datasheet of the ST7701S calls 60 Hz typical and names no maximum. With this setup, it wants at least 640 clocks per line. Arduino's own settings for Zephyr give 61.3 Hz. The command `panel 0` goes back to Arduino's 50.9 Hz until the next power cut or `panel 1`, in case a panel doesn't like it.

**No picture memory.** The panel's controller doesn't store the picture. The chip sends it again from the SDRAM at every refresh, whether it is new or not. A new picture starts at the next refresh.

**Direction.** The panel is upright, so a game in landscape has to turn its picture. With the USB-C connector on the right, the print on the shield can be read normally.

**The graphics accelerator (DMA2D)** can look up colours, blend, fill and copy. It can't rotate or scale, and it doesn't see the processor's cache, so the cache has to be written back first.

## Backlight

The driver on the shield (LV52204) takes commands on a single wire, pin `PB_12`. The timing is the same as in chapter "Digital One-Wire Brightness Dimming" of the datasheet for TI's TPS61165. It accepts a brightness from 0 to 31 and answers each command.

Most of that range looks the same: steps 12, 19 and 31 can't be told apart. That is why the ten brightness levels use steps 1 to 9 and 31. An answer from the driver doesn't prove that the light has changed, so look at the panel when you test this.

## SDRAM

After `Display.begin()`, only 3 MB of the 8 MB are left for `SDRAM.malloc()`, because the core reserves room for two pictures of 1280 × 1024 instead of two of 480 × 800. This gives the unused part back:

```cpp
malloc_addblock((void *)0x60177000, 0x60500000 - 0x60177000);
SDRAM.free(SDRAM.malloc(1024));  // free() merges neighbouring blocks
```

The heap is then one block of 6.5 MB. TyrianBox starts it 48 KB later, because the drawing around the picture comes first.

`Display.begin()` already starts the SDRAM heap. Don't call `SDRAM.begin()` as well, because its default heap overlaps the pictures.

## QSPI flash

| Range | Partition | Format | Holds |
|---|---|---|---|
| 0–1 MB | 1 | FAT | the WiFi firmware and certificates, as Arduino puts them there |
| 1–3 MB | 3 | LittleFS | saved games and settings |
| 3–16 MB | 2 | FAT | the 78 files of the game, with 2.1 MB free |

- The saves come first because Arduino's example `WiFiFirmwareUpdater` always erases 14 to 16 MB. That way it can only damage the game data, which can be copied again.
- Arduino also keeps a raw copy of the WiFi firmware at 15.5 MB. Nothing in core 4.6.0 or the bootloader reads it, and the WiFi chip starts the same without it, so the game data takes its place.
- **Write files in one go.** The FAT library rewrites its table and folder after every write call. Our first attempt wrote 4 KB at a time and erased the same few blocks about 2,800 times. Such flash is likely rated for about 100,000 erases per block.

## Audio jack

| Contact | Signal | Pin |
|---|---|---|
| Tip | left | A13 |
| Ring 1 | right | A12 |
| Ring 2 | microphone | A7 |
| Sleeve | GND | |

Many plugs with four contacts expect GND on ring 2, so they may not work here.

The signal comes straight from the chip's digital-to-analog converter. It rests at 1.65 V, half of the supply, and needs a load of at least 5 kΩ. Powered speakers are fine. Headphones and the charging case of wireless earbuds are not: one such case pulled both pins down to about 0.75 V, and only weak music and noise were left.

## Clock and backup registers

- The board has no battery. Without a coin cell on `VRTC`, the clock starts in 1970 after a power cut.
- The backup registers keep their values during a restart, which is handy for counting crashes. The bootloader uses some of the first ones, and register 8 seems to hold the reason for the last reset (3 for software, 4 for the watchdog). TyrianBox starts at register 20.
- `delay()` can end up to 1 ms early, which adds up if a game counts on it.
