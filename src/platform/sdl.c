// TyrianBox: the small part of SDL 2 that the game uses, plus an on-screen keyboard
// for the places where the original needs a real one. Runs on the GIGA and on the PC.

#define PLATFORM_IMPLEMENTATION
#include "../game/SDL.h"

#include <ctype.h>

// ---------------------------------------------------------------- general

size_t SDL_strlcpy(char *to, const char *from, size_t size)
{
	size_t length = strlen(from);
	if (size > 0)
	{
		size_t copied = length < size - 1 ? length : size - 1;
		memcpy(to, from, copied);
		to[copied] = '\0';
	}
	return length;
}

// ---------------------------------------------------------------- pictures

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int w, int h, int depth, Uint32 r, Uint32 g, Uint32 b, Uint32 a)
{
	(void)flags, (void)depth, (void)r, (void)g, (void)b, (void)a;
	SDL_Surface *surface = platform_malloc(sizeof(*surface));
	surface->w = w;
	surface->h = h;
	surface->pitch = w;
	surface->pixels = platform_picture(w * h);
	return surface;
}

void SDL_FreeSurface(SDL_Surface *surface)
{
	if (surface == NULL)
		return;
	platform_free(surface);
}

int SDL_FillRect(SDL_Surface *surface, const SDL_Rect *rect, Uint32 color)
{
	int x1 = 0, y1 = 0, x2 = surface->w, y2 = surface->h;
	if (rect != NULL)
	{
		x1 = rect->x > 0 ? rect->x : 0;
		y1 = rect->y > 0 ? rect->y : 0;
		x2 = rect->x + rect->w < x2 ? rect->x + rect->w : x2;
		y2 = rect->y + rect->h < y2 ? rect->y + rect->h : y2;
	}
	for (int y = y1; y < y2 && x1 < x2; y++)
		memset((Uint8 *)surface->pixels + y * surface->pitch + x1, color, x2 - x1);
	return 0;
}

// ---------------------------------------------------------------- key names, as in SDL 2

static const char *const keyNames[] =
{
	[SDL_SCANCODE_A] = "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S",
	"T", "U", "V", "W", "X", "Y", "Z", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
	"Return", "Escape", "Backspace", "Tab", "Space", "-", "=", "[", "]", "\\", "#", ";", "'", "`", ",", ".", "/",
	"CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
	"PrintScreen", "ScrollLock", "Pause", "Insert", "Home", "PageUp", "Delete", "End", "PageDown",
	"Right", "Left", "Down", "Up", "Numlock", "Keypad /", "Keypad *", "Keypad -", "Keypad +", "Keypad Enter",
	"Keypad 1", "Keypad 2", "Keypad 3", "Keypad 4", "Keypad 5", "Keypad 6", "Keypad 7", "Keypad 8", "Keypad 9",
	"Keypad 0", "Keypad .",
	[SDL_SCANCODE_LCTRL] = "Left Ctrl", "Left Shift", "Left Alt", "Left GUI",
	"Right Ctrl", "Right Shift", "Right Alt", "Right GUI",
};
enum { KEY_NAMES = sizeof(keyNames) / sizeof(*keyNames) };

const char *SDL_GetScancodeName(SDL_Scancode key)
{
	return (unsigned)key < KEY_NAMES && keyNames[key] != NULL ? keyNames[key] : "";
}

SDL_Scancode SDL_GetScancodeFromName(const char *name)
{
	for (int key = 0; key < KEY_NAMES; key++)
	{
		const char *a = keyNames[key], *b = name;
		if (a == NULL)
			continue;
		while (*a != '\0' && tolower((unsigned char)*a) == tolower((unsigned char)*b))
			a++, b++;
		if (*a == '\0' && *b == '\0')
			return (SDL_Scancode)key;
	}
	return SDL_SCANCODE_UNKNOWN;
}

// ---------------------------------------------------------------- events

static SDL_Event events[64];
static unsigned eventsIn, eventsOut;

int SDL_PushEvent(SDL_Event *event)
{
	if (eventsIn - eventsOut == 64)
		return 0;
	events[eventsIn++ % 64] = *event;
	return 1;
}

static void keyEvent(Uint32 type, SDL_Scancode key)
{
	SDL_Event event = { .type = type };
	event.key.keysym.scancode = key;
	SDL_PushEvent(&event);
}

// ---------------------------------------------------------------- joysticks

struct SDL_Joystick
{
	const char *name;
	Controls now;
};

static SDL_Joystick joysticks[2] = { { .name = "Player 1" }, { .name = "Player 2" } };
static bool waitForRelease = false;  // after typing, until the buttons are up again

static void touchUpdate(void);
static void addTouch(Controls now[2]);

SDL_Joystick *SDL_JoystickOpen(int index)
{
	return &joysticks[index];
}

const char *SDL_JoystickName(SDL_Joystick *joystick)
{
	return joystick->name;
}

static bool anyPressed(const Controls *c)
{
	bool pressed = c->up || c->right || c->down || c->left;
	for (int i = 0; i < PLATFORM_BUTTONS; i++)
		pressed = pressed || c->button[i];
	return pressed;
}

// While the on-screen keyboard is open, it has the controls and the game sees them at rest.
void SDL_JoystickUpdate(void)
{
	Controls now[2];
	touchUpdate();
	platform_read_controls(now);
	if (!anyPressed(&now[0]) && !anyPressed(&now[1]))
		waitForRelease = false;
	if (osk_visible || waitForRelease)
		memset(now, 0, sizeof(now));
	addTouch(now);
	joysticks[0].now = now[0];
	joysticks[1].now = now[1];
}

Sint16 SDL_JoystickGetAxis(SDL_Joystick *joystick, int axis)
{
	return axis == 0 ? joystick->now.x : joystick->now.y;
}

Uint8 SDL_JoystickGetButton(SDL_Joystick *joystick, int button)
{
	return joystick->now.button[button];
}

Uint8 SDL_JoystickGetHat(SDL_Joystick *joystick, int hat)
{
	(void)hat;
	const Controls *c = &joystick->now;
	return (c->up ? SDL_HAT_UP : 0) | (c->right ? SDL_HAT_RIGHT : 0) |
	       (c->down ? SDL_HAT_DOWN : 0) | (c->left ? SDL_HAT_LEFT : 0);
}

// ---------------------------------------------------------------- drawing around the picture

unsigned overlay_changes = 0, usage_changes = 0;
Area overlay_area;
static const Area EVERYWHERE = { 0, 0, LANDSCAPE_W, LANDSCAPE_H };
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
bool osk_visible = false;
int screen_buttons = 1;
int screen_smooth = 1;
int screen_touches = 0;
int touch_speed = 3;

enum { COLUMN_X = 2 * SCREEN_W, COLUMN_W = LANDSCAPE_W - COLUMN_X };  // beside the picture
enum { BELOW_Y = LANDSCAPE_H - STRIP_H };

int picture_left(void)
{
	return screen_buttons || osk_visible ? 0 : (LANDSCAPE_W - 2 * SCREEN_W) / 2;
}

// 3x5 pixels, one octal digit per row
static const uint16_t digitShapes[] =
	{ 075557, 026227, 061247, 061216, 055711, 074616, 034652, 071222, 025252, 025316 };
static const uint16_t letterShapes[] =
	{ 025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227, 011152, 055655, 044447, 057755,
	  065555, 025552, 065644, 025563, 065655, 034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247 };
static const char symbols[] = ".-!'[]/\\;,=:_>%+";
static const uint16_t symbolShapes[] =
	{ 02, 0700, 022202, 022000, 064446, 031113, 011244, 044211, 02024, 024, 07070, 02020, 07, 042124, 051245, 02720 };

static uint16_t shapeOf(char c)
{
	if (c >= '0' && c <= '9')
		return digitShapes[c - '0'];
	if (c >= 'A' && c <= 'Z')
		return letterShapes[c - 'A'];
	const char *symbol = c != '\0' ? strchr(symbols, c) : NULL;
	return symbol != NULL ? symbolShapes[symbol - symbols] : 0;
}

static void drawBox(int x, int y, int w, int h, bool on)
{
	for (int row = y; row < y + h; row++)
		for (int column = x; column < x + w; column++)
		{
			uint8_t mask = 0x80 >> (column & 7);
			if (on)
				overlay[row][column / 8] |= mask;
			else
				overlay[row][column / 8] &= ~mask;
		}
}

static void drawText(int x, int y, const char *text, int size, bool on)
{
	for (; *text != '\0'; text++, x += 4 * size)
		for (int bit = 0, shape = shapeOf(*text); bit < 15; bit++)
			if (shape >> (14 - bit) & 1)
				drawBox(x + bit % 3 * size, y + bit / 3 * size, size, size, on);
}

// A box with one or two lines of text in its middle, filled if it's pressed
static void drawButton(int x, int y, int w, int h, const char *label, int size, bool pressed)
{
	char line[2][20] = { "", "" };
	const char *second = strchr(label, '\n');
	const int lines = second != NULL ? 2 : 1;
	SDL_strlcpy(line[0], label, second != NULL ? (size_t)(second - label) + 1 : sizeof(line[0]));
	if (second != NULL)
		SDL_strlcpy(line[1], second + 1, sizeof(line[1]));

	drawBox(x + 3, y + 3, w - 6, h - 6, true);
	if (!pressed)
		drawBox(x + 5, y + 5, w - 10, h - 10, false);
	for (int i = 0; i < lines; i++)
	{
		const int width = (4 * (int)strlen(line[i]) - 1) * size, height = (7 * lines - 2) * size;
		drawText(x + (w - width) / 2, y + (h - height) / 2 + i * 7 * size, line[i], size, !pressed);
	}
}

// A triangle between two distances from a point, in a direction from 0 to 3: up, right, down, left.
// Its sides run along the diagonals, and its tip is at the first distance or at the second one.
static void drawTriangle(int x, int y, int direction, int first, int second, bool tipFirst, bool on)
{
	for (int i = first; i < second; i++)
	{
		const int half = tipFirst ? i - first + 1 : second - i;
		if (direction == 0 || direction == 2)
			drawBox(x - half, direction == 0 ? y - 1 - i : y + i, 2 * half, 1, on);
		else
			drawBox(direction == 3 ? x - 1 - i : x + i, y - half, 1, 2 * half, on);
	}
}

// A quarter of a square that is cut along its diagonals, with an arrow in it
static void drawArrow(int x, int y, int size, int direction, bool pressed)
{
	x += size / 2;
	y += size / 2;
	drawTriangle(x, y, direction, 4, size / 2 - 3, true, true);
	if (!pressed)
		drawTriangle(x, y, direction, 7, size / 2 - 5, true, false);
	drawTriangle(x, y, direction, 41, 61, false, !pressed);
}

// ---------------------------------------------------------------- on-screen keyboard

// For names, secret words and DOS options. The original has only capitals too.
static const char characters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-!";
enum { KEYS_ACROSS = 4, KEYS_DOWN = 10, KEYS = KEYS_ACROSS * KEYS_DOWN };
enum { DELETE = KEYS, ENTER, CLOSE, ALL_KEYS, NO_KEY };  // the keys above the picture

enum { CLICK_MS = 80, HOLD_MS = 200, OPEN_MS = 700, REPEAT_DELAY_MS = 350, REPEAT_MS = 70 };

static bool oskForText;     // opened by the game for a name, not by the player
static int oskKey;          // the selected one
static int oskLetter;       // the last one that was selected beside the picture
enum { MOST_KEYS = 7 };
static Uint8 down[MOST_KEYS];  // the keys that are down now
static Uint32 downSince;
static Controls before;
static Uint32 repeatAt;
static Uint8 taps[8];       // typed with a finger, not handled yet
static unsigned tapsIn, tapsOut;

static void drawUsage(void);

static SDL_Scancode keyOf(char c)
{
	char name[2] = { c, '\0' };
	return c == ' ' ? SDL_SCANCODE_SPACE : c == '!' ? SDL_SCANCODE_1 : SDL_GetScancodeFromName(name);
}

static void oskDraw(void)
{
	const char *const labels[] = { "DELETE", "ENTER", oskForText ? "CANCEL" : "CLOSE" };

	memset(overlay, 0, OVERLAY_SIZE);
	for (int i = 0; i < 3; i++)
	{
		const int x = i * COLUMN_X / 3;
		drawButton(x, 0, (i + 1) * COLUMN_X / 3 - x, STRIP_H, labels[i], 4, oskKey == DELETE + i);
	}
	for (int i = 0; i < KEYS; i++)
	{
		const int size = 6, w = COLUMN_W / KEYS_ACROSS, h = LANDSCAPE_H / KEYS_DOWN;
		const int x = COLUMN_X + i % KEYS_ACROSS * w, y = i / KEYS_ACROSS * LANDSCAPE_H / KEYS_DOWN;
		const char label[2] = { characters[i], '\0' };
		const bool selected = i == oskKey;
		if (selected)
			drawBox(x, y, w, h, true);
		drawText(x + (w - 3 * size) / 2, y + (h - 5 * size) / 2, label, size, !selected);
		if (characters[i] == ' ')
			drawBox(x + 6, y + h - 12, w - 12, 4, !selected);
	}
	drawUsage();
	overlay_area = EVERYWHERE;
	overlay_changes++;
}

static int keyAt(int x, int y)
{
	if (x >= COLUMN_X)
		return y * KEYS_DOWN / LANDSCAPE_H * KEYS_ACROSS + (x - COLUMN_X) * KEYS_ACROSS / COLUMN_W;
	return y < STRIP_H + 16 ? DELETE + x * 3 / COLUMN_X : NO_KEY;
}

static void oskSelect(int key)
{
	if (key == oskKey)
		return;
	oskKey = key;
	if (key < KEYS)
		oskLetter = key;
	oskDraw();
}

static void oskOpen(bool forText)
{
	oskForText = forText;
	oskKey = oskLetter = 0;
	tapsIn = tapsOut = 0;
	Controls now[2];
	platform_read_controls(now);
	before = now[0];
	repeatAt = platform_ticks() + REPEAT_DELAY_MS;
	osk_visible = true;
	oskDraw();
}

static void oskClose(void)
{
	if (!osk_visible)
		return;
	osk_visible = false;
	waitForRelease = true;
}

void SDL_StartTextInput(void)
{
	oskOpen(true);
}

void SDL_StopTextInput(void)
{
	oskClose();
}

// Presses keys together, in this order. They come up again a moment later.
static void pressKeys(const Uint8 keys[MOST_KEYS])
{
	if (down[0] != SDL_SCANCODE_UNKNOWN)
		return;
	memcpy(down, keys, MOST_KEYS);
	for (int i = 0; i < MOST_KEYS && down[i] != SDL_SCANCODE_UNKNOWN; i++)
		keyEvent(SDL_KEYDOWN, down[i]);
	downSince = platform_ticks();
}

static void type(SDL_Scancode key, char character)
{
	pressKeys((const Uint8[MOST_KEYS]){ key });
	if (character != '\0')
	{
		SDL_Event event = { .type = SDL_TEXTINPUT };
		event.text.text[0] = character;
		SDL_PushEvent(&event);
	}
}

static void releaseKeys(void)
{
	if (down[0] == SDL_SCANCODE_UNKNOWN)
		return;
	if (eventsIn != eventsOut)
		downSince = platform_ticks();  // the game hasn't seen all of them go down yet
	else if (platform_ticks() - downSince >= HOLD_MS)
	{
		for (int i = 0; i < MOST_KEYS && down[i] != SDL_SCANCODE_UNKNOWN; i++)
			keyEvent(SDL_KEYUP, down[i]);
		down[0] = SDL_SCANCODE_UNKNOWN;
	}
}

static bool leftOf(const Controls *c)  { return c->left || c->x < -16000; }
static bool rightOf(const Controls *c) { return c->right || c->x > 16000; }
static bool upOf(const Controls *c)    { return c->up || c->y < -16000; }
static bool downOf(const Controls *c)  { return c->down || c->y > 16000; }

static void oskPress(int key)
{
	if (key == DELETE)
		type(SDL_SCANCODE_BACKSPACE, '\0');
	else if (key == ENTER)
		type(SDL_SCANCODE_RETURN, '\0');
	else if (key == CLOSE && oskForText)
		type(SDL_SCANCODE_ESCAPE, '\0');
	else if (key == CLOSE)
		oskClose();
	else if (key < KEYS)
		type(keyOf(characters[key]), characters[key]);
}

static void oskUpdate(void)
{
	Controls both[2];
	platform_read_controls(both);
	const Controls now = both[0], old = before;
	before = now;

	const int x = rightOf(&now) - leftOf(&now), y = downOf(&now) - upOf(&now);
	const bool fresh = x != rightOf(&old) - leftOf(&old) || y != downOf(&old) - upOf(&old);
	if (fresh || (Sint32)(platform_ticks() - repeatAt) >= 0)
	{
		repeatAt = platform_ticks() + (fresh ? REPEAT_DELAY_MS : REPEAT_MS);
		// The keys above the picture come before the A and after the last character
		const int key = oskKey < KEYS ? (oskKey + y * KEYS_ACROSS + KEYS) % KEYS : oskKey;
		oskSelect((key + x + ALL_KEYS) % ALL_KEYS);
	}

	if (down[0] != SDL_SCANCODE_UNKNOWN)
		return;  // one key at a time

#define PRESSED(name) (now.button[PLATFORM_##name] && !old.button[PLATFORM_##name])
	oskPress(tapsIn != tapsOut ? taps[tapsOut++ % 8] : PRESSED(FIRE) ? oskKey : PRESSED(CHANGE_FIRE) ? DELETE :
	         PRESSED(MENU) ? ENTER : PRESSED(PAUSE) ? CLOSE : NO_KEY);
#undef PRESSED
}

// ---------------------------------------------------------------- touch panel

enum
{
	OPEN_KEYBOARD = 0,
	FIRE = 1 << PLATFORM_FIRE,
	CHANGE_FIRE = 1 << PLATFORM_CHANGE_FIRE,
	LEFT_SIDEKICK = 1 << PLATFORM_LEFT_SIDEKICK,
	RIGHT_SIDEKICK = 1 << PLATFORM_RIGHT_SIDEKICK,
	MENU = 1 << PLATFORM_MENU,
	PAUSE = 1 << PLATFORM_PAUSE,
	UP = 1 << PLATFORM_BUTTONS,  // the stick's directions, only for menus
	RIGHT = UP << 1,
	DOWN = UP << 2,
	LEFT = UP << 3,
};

typedef struct
{
	Sint16 x, y, w, h;
	Uint16 presses;  // these buttons of the joystick
	const char *label;
	Uint8 keys[MOST_KEYS];  // instead: these keys, when the finger goes up
} Button;

#define KEY(name) SDL_SCANCODE_##name
#define ARROWS COLUMN_X, 80, COLUMN_W, COLUMN_W  // one square for the four, see arrowAt()
#define ARROWS_OK_BACK \
	{ ARROWS, UP, "" }, { ARROWS, RIGHT, "" }, { ARROWS, DOWN, "" }, { ARROWS, LEFT, "" }, \
	{ COLUMN_X, 240, COLUMN_W, 120, FIRE, "OK" }, \
	{ COLUMN_X, 360, COLUMN_W, 120, CHANGE_FIRE, "BACK" }
#define ABOVE_ARROWS COLUMN_X, 0, COLUMN_W, 80
#define IN_COLUMN(place, places) COLUMN_X, place * LANDSCAPE_H / places, COLUMN_W, LANDSCAPE_H / places

enum { MOST_BUTTONS = 10 };
static const Button buttons[SCREENS][MOST_BUTTONS] =
{
	[SCREEN_MENU] = { ARROWS_OK_BACK },
	[SCREEN_TITLE] = { ARROWS_OK_BACK, { ABOVE_ARROWS, OPEN_KEYBOARD, "KEYBOARD" } },
	[SCREEN_ENGAGE] = { ARROWS_OK_BACK, { ABOVE_ARROWS, 0, "SUICIDE\nLEVEL", { KEY(SCROLLLOCK) } } },
	[SCREEN_DIFFICULTY] = { ARROWS_OK_BACK, { ABOVE_ARROWS, 0, "HARDER", { KEY(TAB) } } },
	[SCREEN_SHOP] = { ARROWS_OK_BACK, { ABOVE_ARROWS, 0, "HELP", { KEY(F1) } } },
	[SCREEN_REAR_GUN] = { ARROWS_OK_BACK, { ABOVE_ARROWS, 0, "FIRE MODE", { KEY(SLASH) } } },
	[SCREEN_JUKEBOX] =
	{
		{ IN_COLUMN(0, 6), 0, "NEXT\nSONG", { KEY(RIGHT) } },
		{ IN_COLUMN(1, 6), 0, "PREVIOUS\nSONG", { KEY(LEFT) } },
		{ IN_COLUMN(2, 6), 0, "RESTART", { KEY(R) } },
		{ IN_COLUMN(3, 6), 0, "STOP", { KEY(S) } },
		{ IN_COLUMN(4, 6), 0, "HIDE\nTEXT", { KEY(SPACE) } },
		{ IN_COLUMN(5, 6), 0, "QUIT", { KEY(ESCAPE) } },
		{ 0, 0, 160, STRIP_H, 0, "SOUNDS", { KEY(SLASH) } },
		{ 160, 0, 160, STRIP_H, 0, "PLAY", { KEY(SEMICOLON) } },
		{ 320, 0, 160, STRIP_H, 0, "PREVIOUS", { KEY(COMMA) } },
		{ 480, 0, 160, STRIP_H, 0, "NEXT", { KEY(PERIOD) } },
	},
	[SCREEN_PAUSE] =
	{
		{ 200, 0, 200, STRIP_H, PAUSE, "CONTINUE" },
		{ IN_COLUMN(0, 7), 0, "HELP", { KEY(F1) } },
		{ IN_COLUMN(1, 7), 0, "HYPER SPEED", { KEY(BACKSPACE), KEY(1) } },
		{ IN_COLUMN(2, 7), 0, "RANDOM MUSIC", { KEY(BACKSPACE), KEY(SCROLLLOCK) } },
		{ IN_COLUMN(3, 7), 0, "COLOR FILTER", { KEY(BACKSPACE), KEY(MINUS) } },
		{ IN_COLUMN(4, 7), 0, "NORT SHIP", { KEY(F9), KEY(F2), KEY(F4), KEY(F6), KEY(F7), KEY(BACKSLASH), KEY(SLASH) } },
		{ IN_COLUMN(5, 7), 0, "SKIP LEVEL", { KEY(F2), KEY(F6), KEY(F7) } },
		{ IN_COLUMN(6, 7), 0, "INVINCIBLE", { KEY(F2), KEY(F3), KEY(F6) } },
	},
	[SCREEN_DESTRUCT_PAUSE] =  // the first key only ends the pause: the game forgets that one
	{
		{ 200, 0, 200, STRIP_H, PAUSE, "CONTINUE" },
		{ IN_COLUMN(0, 3), 0, "2 PLAYERS", { KEY(F12), KEY(F10) } },
		{ IN_COLUMN(1, 3), 0, "NEW MAP", { KEY(F12), KEY(BACKSPACE) } },
		{ IN_COLUMN(2, 3), 0, "HELP", { KEY(F12), KEY(F1) } },
	},
	[SCREEN_LEVEL] =
	{
		// In the order in which a thumb slides, from the bottom
		{ IN_COLUMN(3, 4), FIRE | LEFT_SIDEKICK | RIGHT_SIDEKICK, "FIRE +\nSIDEKICKS" },
		{ IN_COLUMN(2, 4), FIRE, "FIRE" },
		{ IN_COLUMN(1, 4), LEFT_SIDEKICK | RIGHT_SIDEKICK, "SIDEKICKS" },
		{ COLUMN_X, 0, COLUMN_W / 2, LANDSCAPE_H / 4, LEFT_SIDEKICK, "LEFT\nSIDE" },
		{ COLUMN_X + COLUMN_W / 2, 0, COLUMN_W / 2, LANDSCAPE_H / 4, RIGHT_SIDEKICK, "RIGHT\nSIDE" },
		{ 0, 0, 200, STRIP_H, MENU, "MENU" },
		{ 200, 0, 200, STRIP_H, PAUSE, "PAUSE" },
		{ 400, 0, 240, STRIP_H, CHANGE_FIRE, "FIRE MODE" },
	},
	[SCREEN_DESTRUCT] =
	{
		{ COLUMN_X, 0, COLUMN_W, 160, FIRE, "FIRE" },
		{ COLUMN_X, 160, COLUMN_W, 160, RIGHT_SIDEKICK, "WEAPON" },
		{ COLUMN_X, 320, COLUMN_W, 160, CHANGE_FIRE, "UNIT" },
		{ 0, 0, 200, STRIP_H, MENU, "MENU" },
		{ 200, 0, 200, STRIP_H, PAUSE, "PAUSE" },
	},
};

typedef struct
{
	bool down;
	bool clicked;       // the game was told that the mouse button is down
	enum { NOTHING, PRESS, STEER, CHOOSE, TYPE } does;  // decided where it lands
	const Button *button;  // for PRESS
	int x, y;
	int fromX, fromY;   // the middle of the imitated stick
} Finger;
static Finger fingers[FINGERS];
static int touchMode = TOUCH_MENU, touchJoystick = 0;
static int screen = SCREEN_MENU, leftOut = 0;
static bool clicking = false;  // the game was told about a click, but not yet about its end
static Uint32 clickedAt;

void touch_screen(int which, int left_out)
{
	if (touchMode != TOUCH_MENU)
		return;
	if (screen != which && osk_visible && !oskForText)
		oskClose();  // it was for the screen before
	screen = which;
	leftOut = left_out;
}

static void mouseButton(int x, int y, bool isDown);

void touch_mode(int mode)
{
	for (int i = 0; i < FINGERS; i++)
	{
		Finger *f = &fingers[i];
		if (f->clicked)
			mouseButton(f->x, f->y, false);  // otherwise a pause ends at once while a finger steers
		f->clicked = false;
		if (f->does == PRESS && f->button->presses & (MENU | PAUSE))
			f->does = NOTHING;  // it has done its work
	}
	touchMode = mode;
	screen = mode == TOUCH_STEER ? SCREEN_LEVEL : mode == TOUCH_STICK ? SCREEN_DESTRUCT : SCREEN_MENU;
	leftOut = 0;
	if (mode == TOUCH_STICK)
		touchJoystick = 0;  // Destruct gives the first one to the first player
}

void touch_joystick(int index)
{
	touchJoystick = index;
}

// NULL if there is no such button
static const Button *buttonOf(int which, int i)
{
	int count = 0;
	while (count < MOST_BUTTONS && buttons[which][count].w > 0)
		count++;
	return screen_buttons && i < count - (which == screen ? leftOut : 0) ? &buttons[which][i] : NULL;
}

// The arrows share a square, cut along its diagonals. A finger that slides keeps its arrow until it
// is clearly in another one.
static int arrowAt(const Button *b, int x, int y, int before)
{
	const int dx = x - b->x - b->w / 2, dy = y - b->y - b->h / 2;
	if (before != 0 && abs(abs(dx) - abs(dy)) < 12)
		return before;
	return abs(dx) > abs(dy) ? (dx > 0 ? RIGHT : LEFT) : (dy > 0 ? DOWN : UP);
}

static const Button *buttonAt(int which, int x, int y, const Button *before)
{
	const Button *b;
	for (int i = 0; (b = buttonOf(which, i)) != NULL; i++)
	{
		const int more = b->h == STRIP_H ? 16 : 0;  // the thin ones react a little beyond their edge
		if (x >= b->x && x < b->x + b->w && y >= b->y - more && y < b->y + b->h + more &&
		    (b->presses < UP || b->presses == arrowAt(b, x, y, before != NULL && before->presses >= UP ? before->presses : 0)))
			return b;
	}
	return NULL;
}

bool touch_menu_held(void)
{
	Touch touches[FINGERS];
	platform_read_touches(touches);
	for (int i = 0; i < FINGERS; i++)
	{
		const Button *b = touches[i].down ? buttonAt(SCREEN_LEVEL, touches[i].x, touches[i].y, NULL) : NULL;
		if (b != NULL && b->presses == MENU)
			return true;
	}
	return false;
}

// A thumb can stay on a button of a level while a menu is open, where OK and BACK are at the same
// place. It does nothing there, and goes on afterwards.
static bool rests(const Finger *f)
{
	return touchMode == TOUCH_MENU && f->button >= buttons[SCREEN_LEVEL];
}

// In the game's pixels, at the nearest edge if it's beside the picture
static int pictureX(int x)
{
	x = (x - picture_left()) / 2;
	return x < 0 ? 0 : x < SCREEN_W ? x : SCREEN_W - 1;
}

static int pictureY(int y)
{
	y = (y - STRIP_H) / 2;
	return y < 0 ? 0 : y < SCREEN_H ? y : SCREEN_H - 1;
}

static void mouseMoved(int x, int y, int dx, int dy)
{
	SDL_Event event = { .type = SDL_MOUSEMOTION };
	event.motion.x = pictureX(x);
	event.motion.y = pictureY(y);
	event.motion.xrel = dx * touch_speed;  // quarters of a game pixel, of which two are as far as the finger
	event.motion.yrel = dy * touch_speed;
	SDL_PushEvent(&event);
}

static void mouseButton(int x, int y, bool isDown)
{
	SDL_Event event = { .type = isDown ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP };
	event.button.x = pictureX(x);
	event.button.y = pictureY(y);
	event.button.button = SDL_BUTTON_LEFT;
	SDL_PushEvent(&event);
}

static bool insidePicture(const Finger *f)
{
	const int x = f->x - picture_left();
	return x >= 0 && x < 2 * SCREEN_W && f->y >= STRIP_H && f->y < BELOW_Y;
}

static void steer(Finger *f)
{
	f->does = STEER;
	if (touchMode == TOUCH_STEER)
	{
		mouseButton(f->x, f->y, true);  // ends a demo, for example. It doesn't fire.
		f->clicked = true;
	}
}

static void pointAtKey(const Finger *f)
{
	const int key = keyAt(f->x, f->y);
	if (key != NO_KEY)
		oskSelect(key);
}

static void fingerDown(Finger *f)
{
	f->does = NOTHING;
	f->clicked = false;
	f->fromX = f->x;
	f->fromY = f->y;
	if (osk_visible)
	{
		f->does = TYPE;
		pointAtKey(f);
		return;
	}
	const Button *b = buttonAt(screen, f->x, f->y, NULL);
	if (b != NULL)
	{
		f->button = b;
		if (b->presses == OPEN_KEYBOARD && b->keys[0] == 0)
			oskOpen(false);
		else
			f->does = PRESS;
		return;
	}
	for (int i = 0; i < FINGERS; i++)
		if (&fingers[i] != f && fingers[i].down && (fingers[i].does == STEER || fingers[i].does == CHOOSE))
			return;  // one finger is enough
	if (touchMode == TOUCH_MENU)
	{
		if (!insidePicture(f))
			return;
		f->does = CHOOSE;
		mouseMoved(f->x, f->y, 0, 0);
	}
	else
		steer(f);
}

static void fingerMoved(Finger *f, int x, int y)
{
	const int dx = x - f->x, dy = y - f->y;
	f->x = x;
	f->y = y;
	if (f->does == TYPE && osk_visible)
		pointAtKey(f);
	else if (f->does == STEER && touchMode == TOUCH_STEER)
	{
		if (!f->clicked)
			steer(f);  // the level goes on after a menu
		mouseMoved(x, y, dx, dy);
	}
	else if (f->does == CHOOSE)
	{
		if (touchMode == TOUCH_MENU)
			mouseMoved(x, y, 0, 0);  // the game marks what is under the finger
		else
			steer(f);  // a level has started
	}
	else if (f->does == PRESS && !rests(f))
	{
		const Button *b = buttonAt(screen, x, y, f->button);
		if (b != NULL && b->presses != 0 && f->button->presses != 0 && (b->presses >= UP) == (f->button->presses >= UP))
			f->button = b;  // it slid to another one, but not from an arrow to OK
	}
}

static void fingerUp(Finger *f)
{
	if (f->clicked)
		mouseButton(f->x, f->y, false);
	if (f->does == CHOOSE && touchMode == TOUCH_MENU && insidePicture(f) && !clicking)
	{
		mouseButton(f->x, f->y, true);
		clicking = true;
		clickedAt = platform_ticks();
	}
	if (f->does == PRESS && f->button->presses == 0 && buttonAt(screen, f->x, f->y, NULL) == f->button)
		pressKeys(f->button->keys);
	if (f->does == TYPE && osk_visible)
	{
		if (tapsIn - tapsOut < 8)
			taps[tapsIn++ % 8] = keyAt(f->x, f->y);
		oskSelect(oskLetter);  // the keys above the picture only light up while a finger is on them
	}
}

static void touchUpdate(void)
{
	if (clicking && eventsIn != eventsOut)
		clickedAt = platform_ticks();  // the game hasn't seen it yet
	else if (clicking && platform_ticks() - clickedAt >= CLICK_MS)
	{
		clicking = false;
		mouseButton(0, 0, false);
	}

	Touch touches[FINGERS];
	platform_read_touches(touches);
	for (int i = 0; i < FINGERS; i++)
	{
		Finger *f = &fingers[i];
		if (touches[i].down && !f->down)
		{
			f->down = true;
			f->x = touches[i].x;
			f->y = touches[i].y;
			fingerDown(f);
		}
		else if (touches[i].down && (touches[i].x != f->x || touches[i].y != f->y))
			fingerMoved(f, touches[i].x, touches[i].y);
		else if (!touches[i].down && f->down)
		{
			f->down = false;
			fingerUp(f);
		}
	}
}

// Adds what the fingers press to a joystick
static void addTouch(Controls now[2])
{
	Controls *c = &now[touchJoystick];
	for (int i = 0; i < FINGERS; i++)
	{
		Finger *f = &fingers[i];
		if (!f->down)
			continue;
		if (f->does == PRESS && !rests(f))
		{
			for (int button = 0; button < PLATFORM_BUTTONS; button++)
				c->button[button] |= f->button->presses >> button & 1;
			if (touchMode == TOUCH_MENU)  // an arrow that is still held must not move the ship
			{
				c->up |= (f->button->presses & UP) != 0;
				c->right |= (f->button->presses & RIGHT) != 0;
				c->down |= (f->button->presses & DOWN) != 0;
				c->left |= (f->button->presses & LEFT) != 0;
			}
		}
		else if (f->does == STEER && touchMode == TOUCH_STICK)
		{
			// The middle follows the finger, so that turning back works at once
			const int edge = 60, dead = 24;
			f->fromX = f->fromX < f->x - edge ? f->x - edge : f->fromX > f->x + edge ? f->x + edge : f->fromX;
			f->fromY = f->fromY < f->y - edge ? f->y - edge : f->fromY > f->y + edge ? f->y + edge : f->fromY;
			c->left |= f->x < f->fromX - dead;
			c->right |= f->x > f->fromX + dead;
			c->up |= f->y < f->fromY - dead;
			c->down |= f->y > f->fromY + dead;
		}
	}
}

static char usage[4][32];

static void drawUsage(void)
{
	static const int lengths[4] = { 8, 7, 7, 14 };  // of the usual texts, so that nothing jumps
	const int size = 3, gap = (2 * SCREEN_W - (8 + 7 + 7 + 14) * 4 * size) / 5;
	for (int y = BELOW_Y; y < LANDSCAPE_H; y++)
		memset(&overlay[y][picture_left() / 8], 0, 2 * SCREEN_W / 8);  // not beside it, there are buttons
	for (int i = 0, x = picture_left() + gap; i < 4; x += lengths[i++] * 4 * size + gap)
		drawText(x, BELOW_Y + (STRIP_H - 5 * size) / 2, usage[i], size, true);
}

// Measures once per second how busy the box is
static void updateUsage(void)
{
	static Uint32 measuredAt;
	if (platform_ticks() - measuredAt < 1000)
		return;
	measuredAt = platform_ticks();
	Usage u;
	platform_usage(&u);
	const int memory = u.memory * 10 / (1024 * 1024), total = u.memory_total * 10 / (1024 * 1024);
	snprintf(usage[0], sizeof(usage[0]), "FPS %2d.%d", u.fps / 10, u.fps % 10);
	snprintf(usage[1], sizeof(usage[1]), "CPU %2d%%", u.cpu);
	snprintf(usage[2], sizeof(usage[2]), "GPU %2d%%", u.gpu);
	snprintf(usage[3], sizeof(usage[3]), "MEM %d.%d/%d.%d MB", memory / 10, memory % 10, total / 10, total % 10);
	drawUsage();
	usage_changes++;
}

// Draws the buttons again if something about them changed
static void drawButtons(void)
{
	static unsigned drawn = ~0u;
	unsigned looks = screen | leftOut << 4 | screen_buttons << 8 | osk_visible << 9, pressed = 0;
	for (int i = 0; i < FINGERS; i++)
		for (int b = 0; b < MOST_BUTTONS && fingers[i].down && fingers[i].does == PRESS; b++)
			if (&buttons[screen][b] == fingers[i].button)
				pressed |= 1u << b;
	looks |= pressed << 10;
	if (looks == drawn)
		return;
	if (osk_visible)  // the keyboard is there instead, and may not be on the panel yet
	{
		drawn = looks;
		return;
	}

	// Pressing a button only changes that one
	overlay_area = EVERYWHERE;
	if (drawn != ~0u && ((looks ^ drawn) & 0x3FF) == 0)
	{
		overlay_area = (Area){ LANDSCAPE_W, LANDSCAPE_H, 0, 0 };
		const Button *changed;
		for (int i = 0; (changed = buttonOf(screen, i)) != NULL; i++)
			if ((looks ^ drawn) >> (10 + i) & 1)
			{
				overlay_area.left = MIN(overlay_area.left, changed->x);
				overlay_area.top = MIN(overlay_area.top, changed->y);
				overlay_area.right = MAX(overlay_area.right, changed->x + changed->w);
				overlay_area.bottom = MAX(overlay_area.bottom, changed->y + changed->h);
			}
	}

	drawn = looks;

	memset(overlay, 0, OVERLAY_SIZE);
	const Button *b;
	for (int i = 0; (b = buttonOf(screen, i)) != NULL; i++)
	{
		if (b->presses < UP)
		{
			const bool tight = strlen(b->label) > 18 || b->w < COLUMN_W || (b->h < 80 && b->h > STRIP_H);
			drawButton(b->x, b->y, b->w, b->h, b->label, tight ? 3 : 4, pressed >> i & 1);
		}
		for (int direction = 0; direction < 4; direction++)
			if (b->presses == UP << direction)
				drawArrow(b->x, b->y, b->w, direction, pressed >> i & 1);
	}
	drawUsage();
	overlay_changes++;
}

static const uint8_t *shownPixels;
static const uint32_t *shownPalette;
static unsigned shownChanges, shownUsage;
static Uint32 shownAt, shownSum, shownRings;
bool show_every_picture = false;

static Uint32 checksum(Uint32 sum, const void *data, size_t size)
{
	const Uint32 *p = data;
	for (size_t i = 0; i < size / 4; i++)
		sum = (sum ^ p[i]) * 16777619;
	return sum;
}

// Changes whenever a ring has to move. In a level, the next picture comes soon enough.
static Uint32 rings(void)
{
	Uint32 sum = 0;
	for (int i = 0; i < FINGERS && screen_touches && touchMode == TOUCH_MENU; i++)
		sum = sum * 16777619 + (fingers[i].down ? fingers[i].x << 16 | fingers[i].y | 1 << 15 : 0);
	return sum;
}

void show_picture(const uint8_t *pixels, const uint32_t *palette)
{
	drawButtons();
	updateUsage();

	// Some pages, such as the high scores, send the same picture on every turn of their loop. Once
	// per second is enough. In a level every picture is new, so it isn't worth looking.
	const bool look = touchMode == TOUCH_MENU && picture_between == NULL && !show_every_picture;
	const Uint32 sum = look ? checksum(checksum(1, pixels, SCREEN_W * SCREEN_H), palette, 256 * 4) : 0;
	if (look && !picture_repeated && pixels == shownPixels && sum == shownSum && shownChanges == overlay_changes &&
	    shownUsage == usage_changes && shownRings == rings() && platform_ticks() - shownAt < 1000)
		return;

	shownSum = sum;
	shownPixels = pixels;
	shownPalette = palette;
	shownChanges = overlay_changes;
	shownUsage = usage_changes;
	shownRings = rings();
	shownAt = platform_ticks();
	platform_show(pixels, palette);
}

bool picture_repeated = false;
const uint8_t *picture_between = NULL;
bool panel_smooth = false;

// Some menus draw nothing until a key is pressed. The keyboard would stay invisible, and what the
// box says about itself would be out of date.
static void refresh(void)
{
	const Uint32 age = platform_ticks() - shownAt;
	if (shownPixels != NULL && ((shownChanges != overlay_changes && age > 60) || (shownRings != rings() && age >= 14) || age > 1000))
	{
		picture_repeated = true;
		show_picture(shownPixels, shownPalette);
		picture_repeated = false;
	}
}

// The menus call this. Holding both sidekick buttons opens the keyboard.
void osk_check_gesture(void)
{
	static Uint32 since, last;
	const Uint32 now = platform_ticks();
	const Controls *c = &joysticks[0].now;
	if (osk_visible || !c->button[PLATFORM_LEFT_SIDEKICK] || !c->button[PLATFORM_RIGHT_SIDEKICK] || now - last > 200)
		since = now;
	else if (now - since >= OPEN_MS)
		oskOpen(false);
	last = now;
}

SDL_Keymod SDL_GetModState(void)
{
	return osk_visible ? KMOD_SHIFT : KMOD_NONE;  // its letters are capitals
}

int SDL_PollEvent(SDL_Event *event)
{
	touchUpdate();
	if (osk_visible)
		oskUpdate();
	drawButtons();
	refresh();
	releaseKeys();
	if (eventsIn == eventsOut)
		return 0;
	*event = events[eventsOut++ % 64];
	return 1;
}

// ---------------------------------------------------------------- text without the game's fonts

void platform_message(const char *text)
{
	static const uint32_t palette[256] = { 0, 0xFFFFFFFF };
	static uint8_t *picture = NULL;
	if (picture == NULL)
		picture = platform_malloc(SCREEN_H * SCREEN_W);
	memset(picture, 0, SCREEN_H * SCREEN_W);
	for (int x = 4, y = 60; *text != '\0'; text++, x += 8)
	{
		if (*text == '\n')
			x = -4, y += 16;
		else if (x <= SCREEN_W - 8 && y <= SCREEN_H - 10)
			for (int bit = 0, shape = shapeOf(*text); bit < 15; bit++)
				if (shape >> (14 - bit) & 1)
					for (int dot = 0; dot < 4; dot++)
						picture[(y + bit / 3 * 2 + dot / 2) * SCREEN_W + x + bit % 3 * 2 + dot % 2] = 1;
	}
	show_picture(picture, palette);
}

// The original takes options on the DOS command line, such as YESXMAS. Holding the menu
// button at power-on asks for one. Returns the text typed.
const char *platform_ask_option(void)
{
	static char option[16];
	size_t length = 0;
	bool done = false;

	SDL_StartTextInput();
	while (!done)
	{
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_TEXTINPUT && length < sizeof(option) - 1)
				option[length++] = event.text.text[0];
			if (event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_BACKSPACE && length > 0)
				length--;
			if (event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_ESCAPE)
				length = 0;
			if (event.type == SDL_KEYDOWN && (event.key.keysym.scancode == SDL_SCANCODE_RETURN ||
			                                  event.key.keysym.scancode == SDL_SCANCODE_ESCAPE))
				done = true;
		}
		option[length] = '\0';

		char text[120];
		snprintf(text, sizeof(text), "YESXMAS NOXMAS LOOT\nCONSTANT DEATH RECORD\n\nC:\\TYRIAN>FILE0001 %s_", option);
		platform_message(text);
		platform_delay(16);
	}
	SDL_StopTextInput();
	return option;
}

// ---------------------------------------------------------------- saved files

static char *saveData;
static size_t saveSize;
static char savePath[300];
bool saves_on = true;

FILE *save_open(const char *name)
{
	snprintf(savePath, sizeof(savePath), "%s/%s", platform_save_dir(), name);
	return open_memstream(&saveData, &saveSize);
}

void save_close(FILE *file)
{
	fclose(file);

	bool same = !saves_on;
	FILE *old = saves_on ? fopen(savePath, "rb") : NULL;
	if (old != NULL)
	{
		char *content = malloc(saveSize + 1);
		same = content != NULL && fread(content, 1, saveSize + 1, old) == saveSize &&
		       memcmp(content, saveData, saveSize) == 0;
		free(content);
		fclose(old);
	}
	if (!same)
	{
		// The file system keeps the old content until fclose(), so a power cut can't damage it
		FILE *new = fopen(savePath, "wb");
		if (new != NULL)
		{
			setvbuf(new, NULL, _IONBF, 0);
			fwrite(saveData, 1, saveSize, new);
			fclose(new);
		}
		printf("%s %s, %u bytes\n", new != NULL ? "saved" : "error: could not save", savePath, (unsigned)saveSize);
	}
	free(saveData);
	saveData = NULL;
}

void save_set_aside(const char *name)
{
	char from[300], to[300];
	snprintf(from, sizeof(from), "%s/%s", platform_save_dir(), name);
	snprintf(to, sizeof(to), "%s/damaged", platform_save_dir());
	remove(to);
	rename(from, to);
}
