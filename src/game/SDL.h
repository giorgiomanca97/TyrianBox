// TyrianBox: the small part of SDL 2 that the game uses, implemented in ../platform/sdl.c.
#ifndef SDL_H
#define SDL_H

#include "SDL_endian.h"
#include "SDL_types.h"

#define SDL_VERSION_ATLEAST(a, b, c) 0

// ---------------------------------------------------------------- general

#define SDL_INIT_AUDIO 1
#define SDL_INIT_JOYSTICK 2
#define SDL_Init(flags) 0
#define SDL_InitSubSystem(flags) 0
#define SDL_QuitSubSystem(flags) ((void)0)
#define SDL_Quit() ((void)0)
#define SDL_GetError() ""

#define SDL_GetTicks() platform_ticks()
#define SDL_Delay(ms) platform_delay(ms)

size_t SDL_strlcpy(char *to, const char *from, size_t size);

// ---------------------------------------------------------------- pictures, one byte per pixel

typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { int x, y, w, h; } SDL_Rect;

typedef struct
{
	int w, h, pitch;
	void *pixels;
} SDL_Surface;

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a);
void SDL_FreeSurface(SDL_Surface *surface);
int SDL_FillRect(SDL_Surface *surface, const SDL_Rect *rect, Uint32 color);

// ---------------------------------------------------------------- keyboard and mouse

#define SDL_NUM_SCANCODES 256

typedef enum
{
	SDL_SCANCODE_UNKNOWN = 0,
	SDL_SCANCODE_A = 4, SDL_SCANCODE_B, SDL_SCANCODE_C, SDL_SCANCODE_D, SDL_SCANCODE_E, SDL_SCANCODE_F,
	SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_I, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L,
	SDL_SCANCODE_M, SDL_SCANCODE_N, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_Q, SDL_SCANCODE_R,
	SDL_SCANCODE_S, SDL_SCANCODE_T, SDL_SCANCODE_U, SDL_SCANCODE_V, SDL_SCANCODE_W, SDL_SCANCODE_X,
	SDL_SCANCODE_Y, SDL_SCANCODE_Z,
	SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
	SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
	SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_SPACE,
	SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET,
	SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_NONUSHASH, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE,
	SDL_SCANCODE_GRAVE, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_CAPSLOCK,
	SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5, SDL_SCANCODE_F6,
	SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
	SDL_SCANCODE_PRINTSCREEN, SDL_SCANCODE_SCROLLLOCK, SDL_SCANCODE_PAUSE,
	SDL_SCANCODE_INSERT, SDL_SCANCODE_HOME, SDL_SCANCODE_PAGEUP,
	SDL_SCANCODE_DELETE, SDL_SCANCODE_END, SDL_SCANCODE_PAGEDOWN,
	SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP,
	SDL_SCANCODE_NUMLOCKCLEAR, SDL_SCANCODE_KP_DIVIDE, SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_KP_MINUS,
	SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_KP_ENTER,
	SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5,
	SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_0,
	SDL_SCANCODE_KP_PERIOD,
	SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LALT, SDL_SCANCODE_LGUI,
	SDL_SCANCODE_RCTRL, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RALT, SDL_SCANCODE_RGUI,
} SDL_Scancode;

typedef enum
{
	KMOD_NONE = 0,
	KMOD_SHIFT = 0x0003,
	KMOD_CTRL = 0x00C0,
	KMOD_ALT = 0x0300,
	KMOD_GUI = 0x0C00,
} SDL_Keymod;

const char *SDL_GetScancodeName(SDL_Scancode key);
SDL_Scancode SDL_GetScancodeFromName(const char *name);
SDL_Keymod SDL_GetModState(void);

#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3

// The mouse is a finger on the touch panel. While it is relative, it steers the ship.
#define SDL_SetRelativeMouseMode(enable) touch_mode((enable) ? TOUCH_STEER : TOUCH_MENU)

// ---------------------------------------------------------------- events

#define SDL_TEXTINPUTEVENT_TEXT_SIZE 32
#define SDL_RELEASED 0

enum { SDL_KEYDOWN = 1, SDL_KEYUP, SDL_TEXTINPUT, SDL_MOUSEMOTION, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP };

typedef struct
{
	Uint32 type;
	struct
	{
		Uint8 state;
		struct
		{
			SDL_Scancode scancode;
			Uint16 mod;
		} keysym;
	} key;
	struct
	{
		char text[2];
	} text;
	struct
	{
		Sint32 x, y, xrel, yrel;  // x and y in the game's pixels
	} motion;
	struct
	{
		Sint32 x, y;
		Uint8 button;
	} button;
} SDL_Event;

int SDL_PollEvent(SDL_Event *event);
int SDL_PushEvent(SDL_Event *event);

// Show and hide the on-screen keyboard
void SDL_StartTextInput(void);
void SDL_StopTextInput(void);

// ---------------------------------------------------------------- joysticks

typedef struct SDL_Joystick SDL_Joystick;

enum { SDL_HAT_CENTERED = 0, SDL_HAT_UP = 1, SDL_HAT_RIGHT = 2, SDL_HAT_DOWN = 4, SDL_HAT_LEFT = 8 };

#define SDL_IGNORE 0
#define SDL_JoystickEventState(state) ((void)0)
#define SDL_NumJoysticks() 2
#define SDL_JoystickNumAxes(joystick) 2
#define SDL_JoystickNumButtons(joystick) PLATFORM_BUTTONS
#define SDL_JoystickNumHats(joystick) 1
#define SDL_JoystickClose(joystick) ((void)0)

SDL_Joystick *SDL_JoystickOpen(int index);
const char *SDL_JoystickName(SDL_Joystick *joystick);
void SDL_JoystickUpdate(void);
Sint16 SDL_JoystickGetAxis(SDL_Joystick *joystick, int axis);
Uint8 SDL_JoystickGetButton(SDL_Joystick *joystick, int button);
Uint8 SDL_JoystickGetHat(SDL_Joystick *joystick, int hat);

#endif
