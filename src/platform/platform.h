// TyrianBox: everything the game needs from the machine it runs on.
// giga.cpp implements it for the Arduino GIGA, tools/host/host.c for tests on the PC.
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------- time and memory

uint32_t platform_ticks(void);  // milliseconds
void platform_delay(uint32_t ms);
uint32_t platform_random_seed(void);
extern uint32_t platform_demo_seed;  // for tests: if not 0, every demo starts with this seed
void platform_exit(int code) __attribute__((noreturn));  // restarts the box

void *platform_malloc(size_t size);  // from the large memory, never NULL
void *platform_calloc(size_t count, size_t size);
void *platform_realloc(void *old, size_t size);
void platform_free(void *memory);
void *platform_picture(size_t size);  // from the fast memory, zeroed, kept until the box restarts

// More fast memory, for what a level reads and writes most. The large one is much slower, also
// because the panel and the accelerator use it all the time.
enum { TILE_SIZE = 24 * 28, TILES_1 = 72, TILES_2 = 71, TILES_3 = 70 };  // of the three backgrounds
enum { FAST_TILES_1, FAST_TILES_2, FAST_TILES_3, FAST_BETWEEN, FAST_ODD_LINES };  // the last two are pictures
void *platform_fast_memory(int purpose);

// ---------------------------------------------------------------- video

enum { SCREEN_W = 320, SCREEN_H = 200 };         // the game's picture
enum { LANDSCAPE_W = 800, LANDSCAPE_H = 480 };   // the panel as the player sees it
enum { STRIP_H = 40 };                           // panel pixels above and below the doubled picture

// Shows a picture of 320x200 bytes. Each palette entry is a RGB565 colour, twice.
void platform_show(const uint8_t *pixels, const uint32_t *palette);

// What is drawn around the picture, one bit per pixel: the touch buttons or the on-screen keyboard,
// and how busy the box is, in the strip below the picture
extern uint8_t (*const overlay)[LANDSCAPE_W / 8];
enum { OVERLAY_SIZE = LANDSCAPE_H * LANDSCAPE_W / 8, OVERLAY_COLOUR = 0x8410 };  // grey
extern unsigned overlay_changes;   // goes up whenever it needs drawing again
typedef struct { int left, top, right, bottom; } Area;  // right and bottom are just outside
extern Area overlay_area;          // what the last of those changes was about
extern unsigned usage_changes;     // the same, if only the strip below the picture changed
int picture_left(void);            // panel pixels to the left of the picture

typedef struct
{
	int fps;                      // in tenths
	int cpu, gpu;                 // percent of the time that they were busy
	size_t memory, memory_total;  // bytes
} Usage;
void platform_usage(Usage *usage);  // since the last call

extern bool osk_visible;  // the on-screen keyboard
void osk_check_gesture(void);

// The game calls this instead of platform_show(). It remembers the picture, to show it again when
// only the keyboard or the buttons changed.
void show_picture(const uint8_t *pixels, const uint32_t *palette);
extern bool picture_repeated;  // platform_show() gets the last picture again
extern bool show_every_picture;  // for tests: also the ones that are the same as the last

// Pictures between two steps of a level, see between.h
enum { REFRESH_US = 14379 };         // microseconds, if the panel is smooth
extern bool panel_smooth;            // it refreshes as often as a DOS monitor
extern const uint8_t *picture_between;  // not NULL if platform_show() gets such a picture: for the odd lines of the panel
extern int between_limit;            // how often a step may be repeated for each: 0 for none, 2 for a finer picture
typedef struct { uint32_t steps, late, skipped, passes, us, most, step_us; } BetweenStats;
extern BetweenStats between_stats;   // since they were last set to 0
void between_profile(bool on);       // prints how long each kind of drawing took since the last call
uint32_t platform_us(void);
uint32_t platform_refreshes(uint32_t *since);  // of the panel so far, and the microseconds since the last one
void platform_wait_refresh(uint32_t number);
const char *platform_ask_option(void);
void platform_message(const char *text);  // in capitals, up to 39 characters per line

// Set in the game's menus Graphics and Input
extern int screen_upside_down;  // 0 or 1
extern int screen_brightness;   // 1 to 10
extern int screen_dim;          // minutes without anybody playing until the screen gets dark, 0 for never
extern int screen_smooth;       // 1: more pictures between the steps of a level, see between.h
extern int screen_buttons;      // 1: the touch buttons are shown and the picture is on the left
extern int screen_touches;      // 1: a ring shows where each finger is
extern int touch_speed;         // 2 to 6: how far the ship moves, in halves of the finger's own way

// ---------------------------------------------------------------- audio, 16-bit mono

typedef void (*AudioCallback)(void *userdata, uint8_t *stream, int size);
int platform_audio_rate(void);
bool platform_audio_start(AudioCallback callback);
void platform_audio_stop(void);
void platform_audio_lock(void);
void platform_audio_unlock(void);

// ---------------------------------------------------------------- controls

enum
{
	PLATFORM_FIRE,
	PLATFORM_CHANGE_FIRE,
	PLATFORM_LEFT_SIDEKICK,
	PLATFORM_RIGHT_SIDEKICK,
	PLATFORM_MENU,
	PLATFORM_PAUSE,
	PLATFORM_BUTTONS
};

typedef struct
{
	int16_t x, y;                   // analog stick, right and down are positive
	bool up, right, down, left;     // digital stick
	bool button[PLATFORM_BUTTONS];  // true while pressed
} Controls;

void platform_read_controls(Controls controls[2]);

enum { FINGERS = 5 };
typedef struct
{
	bool down;
	int16_t x, y;  // panel pixels, as the player sees it
} Touch;

void platform_read_touches(Touch touches[FINGERS]);  // even the shortest tap is down once

// What a finger on the picture does
enum { TOUCH_MENU, TOUCH_STEER, TOUCH_STICK };  // choose, move the ship, or imitate a stick
void touch_mode(int mode);

// With TOUCH_MENU, some of the game's screens have touch buttons for what the original hides behind
// special keys. Leaves out the last ones if they would do nothing. Every change of touch_mode()
// and fade_black() go back to SCREEN_MENU.
enum
{
	SCREEN_MENU, SCREEN_TITLE, SCREEN_ENGAGE, SCREEN_DIFFICULTY, SCREEN_SHOP, SCREEN_REAR_GUN,
	SCREEN_JUKEBOX, SCREEN_PAUSE, SCREEN_DESTRUCT_PAUSE,
	SCREEN_LEVEL, SCREEN_DESTRUCT,  // with TOUCH_STEER and TOUCH_STICK
	SCREENS
};
void touch_screen(int screen, int left_out);

void touch_joystick(int index);  // which joystick the touch buttons are added to
bool touch_menu_held(void);  // for the start, before any button is shown

// ---------------------------------------------------------------- saved files

const char *platform_save_dir(void);

// Like fopen(name, "wb") and fclose() in the save folder, but the file is only written
// if its content changed, and in one go. This spares the flash.
FILE *save_open(const char *name);
void save_close(FILE *file);
extern bool saves_on;  // for tests: if false, nothing is written until the box restarts
void save_set_aside(const char *name);  // renames a damaged file

#ifdef __cplusplus
}
#endif

// The game's own calls use the large memory, and quitting restarts the box
#if !defined(__cplusplus) && !defined(PLATFORM_IMPLEMENTATION)
#include <stdlib.h>
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef exit
#define malloc platform_malloc
#define calloc platform_calloc
#define realloc platform_realloc
#define free platform_free
#define exit platform_exit
#endif

#endif
