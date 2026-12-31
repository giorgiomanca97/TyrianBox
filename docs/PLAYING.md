# How to play

- [On the touch screen](#on-the-touch-screen)
- [With sticks and buttons](#with-sticks-and-buttons)
- [Two players](#two-players)
- [Settings](#settings)
- [Secrets](#secrets)
- [The line below the picture](#the-line-below-the-picture)
- [When nobody plays](#when-nobody-plays)

## On the touch screen

### Menus

Use the arrows, OK and BACK at the right. Hold an arrow to keep moving. Left and right change a value, such as the volume or the power of a weapon.

You can also tap the picture. Put a finger on a line, slide if you missed it, and lift the finger to choose it. In the shop, the first tap marks a line and the second one chooses it.

### In a level

<p align="center">
  <img src="images/buttons.png" width="640" alt="A level with MENU, PAUSE and FIRE MODE above the picture, and the weapons at the right">
</p>

**Steer** with one thumb, anywhere on the picture or below it. The ship follows your finger and moves 1.5 times as far, which you can change. Steering never fires.

**Fire** with the other thumb, at the right. You can slide from one button to the next. From the bottom:

| Button | Fires |
|---|---|
| FIRE + SIDEKICKS | everything |
| FIRE | the front and rear guns |
| SIDEKICKS | both sidekicks |
| LEFT SIDE, RIGHT SIDE | one sidekick |

As in the original, FIRE also shoots sidekicks that have unlimited ammunition and don't need to charge.

**Above the picture** are MENU, PAUSE, and FIRE MODE, which switches the rear gun.

### Keyboard

<p align="center">
  <img src="images/keyboard.png" width="640" alt="The keyboard at the right of the title screen, with DELETE, ENTER and CLOSE above the picture">
</p>

It opens by itself when the game asks for a name. On the title screen, KEYBOARD opens it for the [secret words](#secrets).

## With sticks and buttons

[Wiring](WIRING.md) shows how to connect them. They work next to the touch screen.

| | In a level | In menus |
|---|---|---|
| Fire | front and rear guns | confirm |
| Change fire mode | mode of the rear gun | back |
| Sidekick buttons | left and right sidekick | hold both for a second: keyboard |
| Menu | menu of the level | confirm |
| Pause | pause | back |

On the keyboard, move with the stick. Fire types a letter, change fire mode deletes one, menu is Enter, and pause closes it.

## Two players

Choose "2 Player Arcade". The touch screen belongs to the first player, and works next to their stick. To give it to the second player, set "Player 2 Input" to "Touch" in the game's menu.

## Settings

Most of them are in Setup on the title screen. Settings are saved when you leave the menu.

| Setting | Where | What it does |
|---|---|---|
| Picture | Setup > Graphics | turns the picture upside down, for a box that stands the other way round |
| Brightness | Setup > Graphics | ten levels |
| Auto Dim | Setup > Graphics | how long after the last touch or button the screen gets dark: 1, 2, 5 (default), 15 or 30 minutes, or never |
| Detail Level | Setup > Graphics, and in the game's menus | see below |
| Game Speed | Setup > Graphics, and in the game's menus | see below |
| Smooth Motion | Setup > Graphics | more pictures per second, see below |
| Touch Buttons | Input | hides the touch buttons and moves the picture to the middle. Firing then needs a real button |
| Touch Speed | Input | how far the ship moves when your finger does |
| Show Touches | Input | draws a ring where each finger touches the screen, for videos or to show somebody how to play |
| Stick Type, Stick Speed, Stick Dead Zone | Input | adjusts the sticks |
| Christmas | Setup | Christmas graphics and voices, in any month. The box restarts to load them |

The Input page is in Setup, and also under Options in the game.

### Detail level

It only changes how a level looks, not how it plays. The original offered it only inside a level and hid two of the six. The names are newer too:

| Level | Name in the original | What a level shows |
|---|---|---|
| Low | Low | no clouds, no shadows, solid explosions, no special effects. Dark levels are lit |
| Normal | Normal | clouds, shadows, see-through explosions, darkness, ice and blur |
| High (default) | High | glowing, rippling lava and water, but no clouds over them |
| Ultra | Laptop VGA (hidden) | clouds over lava and water too |
| Max | Pentium | see-through clouds, and the colour tints of some levels and weapons |
| Wild | Wild (secret) | as Max, with bands of shadow that move across the ground |

### Game speed and Smooth Motion

Tyrian moves everything in steps. The game speed is how many steps there are per second:

| Speed | Steps per second | Pictures per second with Smooth Motion |
|---|---|---|
| Slug Mode | 14 | 70 |
| Slower | 23 | 70 |
| Slow | 28 | 70 |
| Normal | 35 | 70 |
| Turbo | 49 | 49 |
| Hyper (hidden in the original) | 70 | 70 |

**Smooth Motion** is an addition to the original. Between two steps, the box also draws everything on its way from the old place to the new one. The game itself doesn't change. Turbo and Hyper have no such pictures. Without it, you see one picture per step, as in the original.

## Secrets

The original hides some features behind secret words and key combinations. The words work here too: open the keyboard on the title screen and type one, for example `DESTRUCT` for the hidden minigame.

What needs a key combination in the original has a button here, on the screen where it works:

| Screen | Buttons |
|---|---|
| Difficulty | HARDER shows the next hidden difficulty, up to Lord of Game |
| After typing `ENGAGE` | SUICIDE LEVEL, while the picture melts, is easier than the usual one |
| Shop | HELP. For the rear gun, FIRE MODE instead |
| Pause in a level | HELP, HYPER SPEED (three speeds in turn), RANDOM MUSIC, COLOR FILTER, NORT SHIP, SKIP LEVEL, INVINCIBLE. The last two are missing where the original forbids them |
| Pause in Destruct | 2 PLAYERS (the second one needs a stick), NEW MAP, HELP |
| Jukebox | songs, and SOUNDS for the game's sound effects |

The original also has options that you type after its name in DOS. Hold the menu button while the box starts, then type one, for example `YESXMAS`.

## The line below the picture

It shows how busy the box is, once per second:

- **FPS:** new pictures per second. In a level up to 70. Menus stand still until something changes, so it drops to about 1 there. The panel itself always refreshes 69.6 times per second.
- **CPU:** how much of the time the processor is busy, with everything included.
- **GPU:** how much of the time the graphics accelerator is busy. It looks up the colours of each picture and doubles its size.
- **MEM:** how much memory the game uses, out of what it could use.

## When nobody plays

After 30 seconds on the title screen, the game plays its demos. After five minutes without anybody playing, the screen goes down to 10% brightness, also during the demos. Touch it to wake it up. Auto Dim in Setup > Graphics changes the time or switches this off.

"Quit" returns to the title screen, because there is nothing to quit to. To switch the box off, unplug it.
