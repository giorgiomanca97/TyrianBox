# Wiring

Unplug the USB cable before connecting anything. **Never put 5 V on a pin:** the GIGA works with 3.3 V.

The box works without any of these parts. It finds the analog sticks by itself, even when they are plugged in later.

## Buttons and sticks

Each button goes between its pin and GND. No resistors are needed.

| Function | Player 1 | Player 2 |
|---|---|---|
| Fire (confirm in menus) | D22 | D28 |
| Change fire mode (back in menus) | D23 | D29 |
| Left sidekick | D24 | D30 |
| Right sidekick | D25 | D31 |
| Menu | D26 | – |
| Pause (the click of a KY-023 stick, `SW`) | D27 | – |

An analog stick such as the KY-023:

| Stick | Player 1 | Player 2 |
|---|---|---|
| `VRx` | A0 | A2 |
| `VRy` | A1 | A3 |
| `+5V` | **3.3V** pin, despite its label | **3.3V** pin |
| `GND` | GND | GND |

An arcade stick with four switches works too, instead of the analog stick or next to it. Each switch goes between its pin and GND:

| Direction | Player 1 | Player 2 |
|---|---|---|
| Up | D32 | D36 |
| Right | D33 | D37 |
| Down | D34 | D38 |
| Left | D35 | D39 |

All pins are at the top of `src/platform/giga.cpp`. If a stick moves the wrong way, change `STICK_INVERTED` there. Leave the stick alone while the box starts, because it takes that position as the centre.

The second player's controls could also be a separate controller. A stick and four buttons need eight wires, with 3.3 V and GND, so a DB9 plug fits. Keep the cable short, and label the socket so that nobody mistakes it for a serial port.

## Sound

The music and effects come out of the audio jack and of pins A12 and A13, the same on both.

**Don't connect a bare speaker, headphones, or the case of wireless earbuds.** The board has no amplifier, and Arduino warns that a speaker can damage it. Headphones and such cases also draw more current than the pins can give, which leaves weak music and a lot of noise. Use one of these:

- Powered PC speakers, with their input connected to the board's audio jack (tested with Logitech Z207: the input is at the back, the front socket is for headphones). Start with the volume low, because the title screen is much quieter than the levels. Headphones can go in the speakers' own headphone socket.
- A small amplifier such as a PAM8403: its `L` and `R` inputs to A12 and A13, its input ground to GND, its supply to the GIGA's 5V pin. Connect the speakers only to the amplifier's outputs, and never connect a speaker wire to GND.

The signal sits at about 1.65 V when it's quiet. Most amplifiers and powered speakers block that with a capacitor at their input. If yours doesn't, put a 1 µF capacitor in series with each input. To check, play music and run `uv run tools/box.py --seconds 5 stats`: A12 and A13 must swing around 1650 mV. If they stay far below, unplug it.

## Clock (optional)

The box needs the date only for Christmas: in December the game asks whether to turn on its Christmas mode. Without a battery, the clock starts again in 1970 whenever the power is cut. There are four ways around that:

- Switch Christmas on in Setup, in any month.
- Set the clock over USB: `uv run tools/box.py clock`. It lasts until the power is cut.
- Connect a 3 V coin cell such as a CR2032 between the `VRTC` pin (+) and GND. Not a rechargeable one, and never more than 3.6 V.
- Hold the menu button while the box starts and type `YESXMAS`, in any month.

## Power

One 5 V supply over USB-C feeds everything. 2 A should be enough, but the real draw hasn't been measured. If the box restarts when it gets loud, put a 470 µF capacitor or larger across the amplifier's supply.
