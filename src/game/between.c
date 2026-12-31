#include "between.h"

#include "backgrnd.h"
#include "config.h"
#include "nortsong.h"
#include "sprite.h"
#include "varz.h"
#include "vga256d.h"
#include "video.h"

typedef struct
{
	Uint8 op, surface;  // surface 0 is the level's picture, 1 the other one that lava, water, ice and blur need
	Uint16 owner, a;
	Sint16 x, y, b, c;
	const void *data;
} Operation;

enum { MAX_OPERATIONS = 2500 };
typedef struct
{
	int count;
	bool complete;
	Sint16 first[OWNERS];  // -1 if there is none
	Operation operations[MAX_OPERATIONS];
} Step;

static Step *step, *last;
static SDL_Surface between, *const picture = &between;
static Uint8 *odd_lines;

bool noting = false;
int drawn_by = NOBODY;

int between_limit = 2;
BetweenStats between_stats;
static Uint32 step_start;

static bool profiling = false;
static Uint32 op_us[OPS], op_counts[OPS];

// ---------------------------------------------------------------- noting

void begin_level(void)
{
	if (!panel_smooth || !screen_smooth)
		return;
	if (step == NULL)
	{
		step = malloc(sizeof(Step));
		last = malloc(sizeof(Step));
		between = *game_screen;
		between.pixels = platform_fast_memory(FAST_BETWEEN);
		memset(between.pixels, 0, vga_width * vga_height);
		odd_lines = platform_fast_memory(FAST_ODD_LINES);
	}
	step->complete = last->complete = false;
}

void begin_step(void)
{
	if (!panel_smooth || !screen_smooth || step == NULL)
		return;
	Step *const swap = last;
	last = step;
	step = swap;
	step->count = 0;
	step->complete = false;
	memset(step->first, -1, sizeof(step->first));
	drawn_by = NOBODY;
	noting = true;
	step_start = platform_us();
}

void end_step(void)
{
	if (noting)
	{
		step->complete = step->count < MAX_OPERATIONS;
		between_stats.step_us += platform_us() - step_start;
	}
	noting = false;
}

void note(int op, SDL_Surface *surface, int x, int y, const void *data, int a, int b, int c)
{
	if ((surface != game_screen && surface != VGAScreen2) || step->count == MAX_OPERATIONS)
		return;
	if (step->first[drawn_by] < 0)
		step->first[drawn_by] = step->count;
	step->operations[step->count++] = (Operation){ .op = op, .surface = surface != game_screen,
		.owner = drawn_by, .a = a, .x = x, .y = y, .b = b, .c = c, .data = data };
}

bool can_draw_between(void)
{
	return screen_smooth && step != NULL && step->complete && last->complete;
}

int operations_noted(void)
{
	return step->count;
}

void between_profile(bool on)
{
	for (int op = 0; op < OPS && profiling; op++)
		if (op_counts[op] > 0)
			printf("operation %d: %u times, %u us together\n", op, (unsigned)op_counts[op], (unsigned)op_us[op]);
	memset(op_us, 0, sizeof(op_us));
	memset(op_counts, 0, sizeof(op_counts));
	profiling = on;
}

// ---------------------------------------------------------------- repeating

// The same operation in the last step, or NULL
static const Operation *before(const Operation *o)
{
	const int first = last->first[o->owner];
	if (o->owner == NOBODY || first < 0)
		return NULL;
	const int i = first + (o - &step->operations[step->first[o->owner]]);
	const Operation *const was = &last->operations[i];
	return i < last->count && was->owner == o->owner && was->op == o->op ? was : NULL;
}

static int floor_div(int a, int b)
{
	return a >= 0 ? a / b : -((b - 1 - a) / b);
}

// Repeats this step's operations, but only part/parts of the way from the last step. What lies
// between two pixels is rounded down, or up in the vertical direction.
SDL_Surface *draw_between(int part, int parts, bool round_up)
{
	SDL_Surface *const screen = VGAScreen, *const surfaces[2] = { picture, VGAScreen2 };
	const int up = round_up ? parts - 1 : 0;

	const Operation *backgrounds[4] = { NULL };
	for (int i = 0; i < last->count; i++)
		if (last->operations[i].op >= OP_BACKGROUND_1 && last->operations[i].op <= OP_BACKGROUND_3)
			backgrounds[last->operations[i].op - OP_BACKGROUND_1] = &last->operations[i];

	for (int i = 0; i < step->count; i++)
	{
		const Operation *const o = &step->operations[i], *was = before(o);
		SDL_Surface *const s = surfaces[o->surface];
		const Sprite2_array sprites = { .data = (Uint8 *)o->data };
		const int table = o->a >> 10, index = o->a & 1023;
		int x = o->x, y = o->y;
		VGAScreen = s;
		const Uint32 op_start = profiling ? platform_us() : 0;

		// Something else has the same number now if it jumped too far
		if (was != NULL && abs(x - was->x) <= 40 && abs(y - was->y) <= 40)
		{
			x = was->x + floor_div((x - was->x) * part, parts);
			y = was->y + floor_div((y - was->y) * part + up, parts);
		}

		switch (o->op)
		{
		case OP_SPRITE2:          blit_sprite2(s, x, y, sprites, o->a); break;
		case OP_SPRITE2_BLEND:    blit_sprite2_blend(s, x, y, sprites, o->a); break;
		case OP_SPRITE2_DARKEN:   blit_sprite2_darken(s, x, y, sprites, o->a); break;
		case OP_SPRITE2_FILTER:   blit_sprite2_filter(s, x, y, sprites, o->a, o->b); break;
		case OP_SPRITE:           blit_sprite(s, x, y, table, index); break;
		case OP_SPRITE_BLEND:     blit_sprite_blend(s, x, y, table, index); break;
		case OP_SPRITE_HV_UNSAFE: blit_sprite_hv_unsafe(s, x, y, table, index, o->b, o->c); break;
		case OP_SPRITE_HV:        blit_sprite_hv(s, x, y, table, index, o->b, o->c); break;
		case OP_SPRITE_HV_BLEND:  blit_sprite_hv_blend(s, x, y, table, index, o->b, o->c); break;
		case OP_SPRITE_DARK:      blit_sprite_dark(s, x, y, table, index, o->b); break;
		case OP_RECTANGLE:        fill_rectangle_xy(s, x, y, o->b, o->c, o->a); break;
		case OP_FRAME:            JE_rectangle(s, x, y, o->b, o->c, o->a); break;
		case OP_BRIGHT:           JE_barBright(s, x, y, o->b, o->c); break;
		case OP_SHADE:            JE_barShade(s, x, y, o->b, o->c); break;
		case OP_CLEAR:            JE_clr256(s); break;
		case OP_STARS:            draw_starfield_between(s, x, part, parts, up); break;
		case OP_SUPERPIXELS:      draw_superpixels_between(part, parts); break;
		case OP_LAVA:             lava_filter(s, surfaces[o->a]); break;
		case OP_WATER:            water_filter(s, surfaces[o->a]); break;
		case OP_ICED:             iced_blur_filter(s, surfaces[o->a]); break;
		case OP_BLUR:             blur_filter(s, surfaces[o->a]); break;
		case OP_DARKEN:           JE_darkenBackground(o->a); break;
		case OP_TINT:             tint_screen(o->b); break;
		case OP_BRIGHTNESS:       brighten_screen(o->b); break;

		case OP_BACKGROUND_1 ... OP_BACKGROUND_3:
		{
			const int columns = o->op == OP_BACKGROUND_3 ? 15 : 14;
			Uint8 **map = (Uint8 **)o->data;
			was = backgrounds[o->op - OP_BACKGROUND_1];
			if (was != NULL)
			{
				const intptr_t tiles = (Uint8 **)was->data - map;
				const int moved = y - was->y + 28 * (int)(tiles / columns);
				if (tiles % columns == 0 && abs(moved) <= 28)
					y += floor_div(moved * part + up, parts) - moved;
				if (abs(x - was->x) <= 24)
					x = was->x + floor_div((x - was->x) * part, parts);
			}
			for (; y < 0; y += 28)
				map += columns;
			map += 1 - floor_div(x, 24) - 12;
			x -= 24 * floor_div(x, 24);

			if (o->op == OP_BACKGROUND_1)
				SDL_FillRect(s, NULL, 0);
			for (int row = -1; row < 7; row++, map += columns)
				(o->op == OP_BACKGROUND_2_BLEND ? blit_background_row_blend : blit_background_row)(s, x, row * 28 + y, map);
			break;
		}
		}

		if (profiling && op_start != 0)  // 0 if it was switched on in the meantime
		{
			op_us[o->op] += platform_us() - op_start;
			op_counts[o->op]++;
		}
	}

	VGAScreen = screen;
	return picture;
}

// ---------------------------------------------------------------- showing

// The time from here until a picture is ready for the panel: turning it, looking up its colours,
// and waiting for the last one
enum { SHOW_US = 7000 };

bool show_between(void (*compose)(SDL_Surface *picture))
{
	static Uint32 due;      // the refresh at which the last step was to appear
	static Uint32 pass_us;  // how long it takes to repeat a step, on average

	// The hidden speed doesn't wait at all. On the DOS PCs only their own speed limited it, here it
	// is the panel's.
	const int parts = !panel_smooth ? 0 : !smoothScroll ? 1 : refreshes_per_delay(frameCountMax);
	if (parts == 0)
		return false;

	Uint32 since;
	const Sint32 behind = platform_refreshes(&since) - (due + parts);
	if (behind > 3 || behind < -2 * parts)  // after a menu, for example
		due = platform_refreshes(&since);
	between_stats.steps++;
	if (behind > 0)
		between_stats.late++;

	for (int part = 1; part < parts && between_limit > 0; part++)
	{
		if (!can_draw_between())
			break;

		// The panel has two lines for each of the game's. With enough time, the step is repeated for
		// the even and for the odd lines, so that even what moves by one pixel per step is in between.
		const Sint32 left = (Sint32)(due + part - platform_refreshes(&since)) * REFRESH_US - (Sint32)since - SHOW_US;
		const Sint32 pass = pass_us + pass_us / 8;
		const int passes = left < pass ? 0 : left < 2 * pass || between_limit == 1 ? 1 : 2;
		if (passes == 0)
		{
			between_stats.skipped++;
			continue;
		}

		const Uint32 start = platform_us();
		if (passes == 2)
		{
			compose(draw_between(part, parts, false));
			memcpy(odd_lines, VGAScreenSeg->pixels, vga_width * vga_height);
		}
		compose(draw_between(part, parts, passes == 2));
		const Uint32 took = (platform_us() - start) / passes;
		pass_us = pass_us == 0 ? took : (3 * pass_us + took) / 4;
		between_stats.passes += passes;
		between_stats.us += took * passes;
		between_stats.most = MAX(between_stats.most, took);

		platform_wait_refresh(due + part - 1);
		picture_between = passes == 2 ? odd_lines : VGAScreenSeg->pixels;
		JE_showVGA();
		picture_between = NULL;
	}

	due += parts;
	platform_wait_refresh(due - 1);
	return true;
}
