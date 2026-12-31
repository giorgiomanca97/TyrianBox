// Shared by the PC test build of the port (host.c) and the original game (original.c):
// the simulated clock, scripted button presses and frame checksums.

#include "../../src/platform/platform.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint64_t now_us;  // the simulated clock
static int frame_number;

static const char *setting(const char *name, const char *otherwise)
{
	const char *value = getenv(name);
	return value != NULL && value[0] != '\0' ? value : otherwise;
}

// ---------------------------------------------------------------- script

// Each line: <ms> <player 1 or 2> <what> <value>. The time can be relative to the line before,
// such as +500. The value is 1 or 0 for pressed or not, "tap" for a short press, and
// -32767 to 32767 for x and y. "type" enters the value on the on-screen keyboard, _ for a space.
// "<ms> <finger 1 to 5> touch <x>,<y>" puts a finger on the panel (800x480) or moves it, "touch up"
// lifts it, and "press <x>,<y>" is a short touch.
typedef struct { uint32_t at; int player; char what[16]; int value; } Step;
static Step steps[40000];
static int step_count, step_next;
static Controls state[2];
static Touch touched[FINGERS];

static int by_time(const void *a, const void *b)
{
	const Step *first = a, *second = b;
	return first->at != second->at ? (first->at > second->at) - (first->at < second->at) : (first > second) - (first < second);
}

static void add_step(uint32_t at, int player, const char *what, int value)
{
	Step s = { at, player, "", value };
	strcpy(s.what, what);
	if (step_count < 40000)
		steps[step_count++] = s;
}

static uint32_t add_tap(uint32_t at, int player, const char *what)
{
	add_step(at, player, what, 1);
	add_step(at + 100, player, what, 0);
	return at + 200;
}

// The steps from one row or column to another, the shorter way round
static int steps_between(int from, int to, int count)
{
	const int steps = (to - from + count) % count;
	return steps > count / 2 ? steps - count : steps;
}

static uint32_t add_typing(uint32_t at, int player, const char *text)
{
	static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-!";  // four per row
	int position = 0;
	for (; *text != '\0'; text++)
	{
		const int key = (int)(strchr(keys, *text) - keys);
		int down = steps_between(position / 4, key / 4, 10), right = key % 4 - position % 4;
		position = key;
		for (; down != 0; down -= down > 0 ? 1 : -1)
			at = add_tap(at, player, down > 0 ? "down" : "up");
		for (; right != 0; right -= right > 0 ? 1 : -1)
			at = add_tap(at, player, right > 0 ? "right" : "left");
		at = add_tap(at, player, "fire") + 200;  // the key stays down for a moment
	}
	return at;
}

static void load_script(const char *name)
{
	FILE *f = fopen(name, "r");
	if (f == NULL)
		perror(name), _exit(2);
	char line[200], when[16], what[16], value[32];
	int player;
	uint32_t now = 0;
	while (fgets(line, sizeof(line), f))
	{
		if (sscanf(line, "%15s %d %15s %31s", when, &player, what, value) != 4 || when[0] == '#')
			continue;
		now = when[0] == '+' ? now + atoi(when + 1) : (uint32_t)atoi(when);
		if (strcmp(what, "type") == 0)
			now = add_typing(now, player, value);
		else if (strcmp(what, "touch") == 0 || strcmp(what, "press") == 0)
		{
			int x, y;
			const bool on = sscanf(value, "%d,%d", &x, &y) == 2;
			add_step(now, player, "touch", on ? x * 1000 + y : -1);
			if (strcmp(what, "press") == 0)
				add_step(now + 80, player, "touch", -1);
		}
		else if (strcmp(value, "tap") == 0)
			add_tap(now, player, what);
		else
			add_step(now, player, what, atoi(value));
	}
	fclose(f);
	qsort(steps, step_count, sizeof(*steps), by_time);
}

static void run_script(void)
{
	static const char *const names[] = { "fire", "change", "left_sidekick", "right_sidekick", "menu", "pause" };
	for (; step_next < step_count && steps[step_next].at <= now_us / 1000; step_next++)
	{
		const Step *s = &steps[step_next];
		if (strcmp(s->what, "touch") == 0)
		{
			Touch *t = &touched[s->player - 1];
			t->down = s->value >= 0;
			if (t->down)
				t->x = s->value / 1000, t->y = s->value % 1000;
			continue;
		}
		Controls *c = &state[s->player - 1];
		if (strcmp(s->what, "x") == 0) c->x = s->value;
		else if (strcmp(s->what, "y") == 0) c->y = s->value;
		else if (strcmp(s->what, "up") == 0) c->up = s->value;
		else if (strcmp(s->what, "down") == 0) c->down = s->value;
		else if (strcmp(s->what, "left") == 0) c->left = s->value;
		else if (strcmp(s->what, "right") == 0) c->right = s->value;
		else
			for (int i = 0; i < PLATFORM_BUTTONS; i++)
				if (strcmp(s->what, names[i]) == 0)
					c->button[i] = s->value;
	}
}

// ---------------------------------------------------------------- checksums

static uint32_t crc_of(uint32_t crc, const void *data, size_t size)
{
	const uint8_t *p = data;
	crc = ~crc;
	while (size--)
	{
		crc ^= *p++;
		for (int bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
	}
	return ~crc;
}

// One line per frame: number, checksum of the pixels, checksum with the RGB565 palette
static void log_frame(FILE *f, const uint8_t *pixels, const uint16_t *colours)
{
	const uint32_t crc = crc_of(0, pixels, SCREEN_W * SCREEN_H);
	fprintf(f, "frame %d %08x %08x\n", frame_number, crc, crc_of(crc, colours, 512));
}
