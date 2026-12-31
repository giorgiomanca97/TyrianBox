// TyrianBox on the PC, for tests: runs the same code as the GIGA with a simulated clock,
// as fast as it can, without a window. See run.sh for the settings.

#define PLATFORM_IMPLEMENTATION
#include "../../src/game/SDL.h"

#include <malloc.h>

#include "script.h"
#include "../../src/game/backgrnd.h"
#include "../../src/game/between.h"
#include "../../src/game/video.h"

void __sanitizer_print_stack_trace(void);
int tyrian_main(int argc, char *argv[]);

static uint64_t end_us;
static FILE *hashes, *wave;
static uint32_t dump_from, dump_every, dump_to;
static const char *out_dir;
static uint64_t sound_done;   // samples produced so far
static AudioCallback audio;
static uint32_t frame_cost_us;
static size_t in_use;  // bytes allocated by the game
static int between_shown;
static void skip_levels(void);

// ---------------------------------------------------------------- time

static void advance(uint64_t us)
{
	now_us += us;
	if (audio != NULL)
	{
		int16_t block[256];
		while ((sound_done + 256) * 1000000 / platform_audio_rate() <= now_us)
		{
			audio(NULL, (uint8_t *)block, sizeof(block));
			sound_done += 256;
			if (wave != NULL)
				fwrite(block, 2, 256, wave);
		}
	}
	run_script();
	skip_levels();
	if (now_us >= end_us)
	{
		printf("end: %.1f s simulated, %d frames, %d in between, %zu bytes in use\n", now_us / 1e6, frame_number, between_shown, in_use);
		fflush(NULL);
		if (getenv("WHERE") != NULL)
			__sanitizer_print_stack_trace();
		_exit(0);
	}
}

// Every SKIP simulated ms, presses the keys of the game's cheat for ending a level
static void skip_levels(void)
{
	static const SDL_Scancode keys[] = { SDL_SCANCODE_F2, SDL_SCANCODE_F6, SDL_SCANCODE_F7 };
	static uint64_t next_us;
	static int every = -1;
	static bool down;
	if (every < 0)
		next_us = (every = atoi(setting("SKIP", "0"))) * 1000ull;
	if (every == 0 || now_us < next_us)
		return;
	down = !down;
	next_us += down ? 400000 : every * 1000ull;
	for (int i = 0; i < 3; i++)
	{
		SDL_Event event = { .type = down ? SDL_KEYDOWN : SDL_KEYUP };
		event.key.keysym.scancode = keys[i];
		SDL_PushEvent(&event);
	}
}

uint32_t platform_ticks(void) { return now_us / 1000; }
void platform_delay(uint32_t ms) { advance((ms > 0 ? ms : 1) * 1000ull); }
uint32_t platform_us(void) { return now_us; }

uint32_t platform_refreshes(uint32_t *since)
{
	*since = now_us % REFRESH_US;
	return now_us / REFRESH_US;
}

void platform_wait_refresh(uint32_t number)
{
	uint32_t since;
	while ((int32_t)(number - platform_refreshes(&since)) > 0)
		advance(REFRESH_US - since);
}
uint32_t platform_demo_seed;
uint32_t platform_random_seed(void) { return atoi(setting("SEED", "1")); }

void platform_exit(int code)
{
	printf("exit %d after %.1f s, %d frames\n", code, now_us / 1e6, frame_number);
	fflush(NULL);
	_exit(code == 0 ? 0 : 1);
}

// ---------------------------------------------------------------- memory

static void *checked(void *memory)
{
	if (memory == NULL)
		printf("out of memory\n"), fflush(NULL), abort();
	return memory;
}

void *platform_malloc(size_t size)
{
	void *memory = checked(malloc(size > 0 ? size : 1));
	in_use += malloc_usable_size(memory);
	return memory;
}

void *platform_calloc(size_t count, size_t size)
{
	return memset(platform_malloc(count * size), 0, count * size);
}

void platform_free(void *memory)
{
	if (memory != NULL)
		in_use -= malloc_usable_size(memory);
	free(memory);
}

void *platform_realloc(void *old, size_t size)
{
	void *memory = platform_malloc(size);
	if (old != NULL)
	{
		const size_t before = malloc_usable_size(old);
		memcpy(memory, old, before < size ? before : size);
		platform_free(old);
	}
	return memory;
}
void *platform_picture(size_t size) { return checked(calloc(1, size)); }

void *platform_fast_memory(int purpose)
{
	static void *memory[5];
	const size_t sizes[5] = { TILES_1 * TILE_SIZE, TILES_2 * TILE_SIZE, TILES_3 * TILE_SIZE, SCREEN_W * SCREEN_H, SCREEN_W * SCREEN_H };
	if (memory[purpose] == NULL)
		memory[purpose] = checked(calloc(1, sizes[purpose]));
	return memory[purpose];
}

// ---------------------------------------------------------------- video

// The whole panel in landscape, 800x480, as the GIGA would show it
static void dump(const uint8_t *pixels, const uint32_t *palette)
{
	static uint8_t picture[480][800][3];
	const int left = picture_left();
	for (int y = 0; y < 480; y++)
		for (int x = 0; x < 800; x++)
		{
			uint16_t c = 0;
			if (y >= 40 && y < 440 && x >= left && x < left + 640)
				c = palette[pixels[(y - 40) / 2 * 320 + (x - left) / 2]];
			else if (overlay[y][x / 8] >> (7 - x % 8) & 1)
				c = OVERLAY_COLOUR;
			for (int i = 0; i < FINGERS; i++)  // a white ring where a finger is
			{
				const int dx = x - touched[i].x, dy = y - touched[i].y, square = dx * dx + dy * dy;
				if (touched[i].down && square < 26 * 26 && square > 22 * 22)
					c = 0xFFFF;
			}
			picture[y][x][0] = (c >> 11) * 255 / 31;
			picture[y][x][1] = (c >> 5 & 63) * 255 / 63;
			picture[y][x][2] = (c & 31) * 255 / 31;
		}
	char path[600];
	snprintf(path, sizeof(path), "%s/t%08u.ppm", out_dir, (unsigned)(now_us / 1000));
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6 800 480 255\n");
	fwrite(picture, 1, sizeof(picture), f);
	fclose(f);
}

static uint8_t overlayMemory[LANDSCAPE_H][LANDSCAPE_W / 8];
uint8_t (*const overlay)[LANDSCAPE_W / 8] = overlayMemory;

void platform_usage(Usage *usage)
{
	static uint64_t last_us;
	static int last_frame;
	const uint64_t us = now_us - last_us;
	*usage = (Usage){ us > 0 ? (frame_number - last_frame) * 10000000ull / us : 0, 0, 0, in_use, 6804608 };
	last_us = now_us;
	last_frame = frame_number;
}

// The box only draws the area that changed around the picture. That must be enough.
static void check_overlay(void)
{
	static uint8_t shown[LANDSCAPE_H][LANDSCAPE_W / 8];
	static unsigned changes = ~0u, usage;
	if (changes == overlay_changes && usage == usage_changes)
		return;
	const Area everywhere = { 0, 0, LANDSCAPE_W, LANDSCAPE_H }, strip = { 0, LANDSCAPE_H - STRIP_H, LANDSCAPE_W, LANDSCAPE_H };
	const Area areas[2] = { changes == ~0u || overlay_changes - changes > 1 ? everywhere : changes == overlay_changes ? strip : overlay_area, strip };
	for (int i = 0; i < 2; i++)
		for (int y = areas[i].top; y < areas[i].bottom; y++)
			for (int x = areas[i].left; x < areas[i].right; x++)
				shown[y][x / 8] = (shown[y][x / 8] & ~(0x80 >> x % 8)) | (overlay[y][x / 8] & 0x80 >> x % 8);
	if (memcmp(shown, overlay, sizeof(shown)) != 0)
		printf("error: more changed around the picture than the area says\n"), memcpy(shown, overlay, sizeof(shown));
	changes = overlay_changes;
	usage = usage_changes;
}

extern bool youAreCheating;  // the game's own switch

// With SMOOTH: repeats each step of a level in full, which must give the game's own picture.
// Sparks on their last step are left out, five pixels each, and what blurs also depends on the last picture.
static void check_step(void)
{
	static uint32_t seen;
	static int steps, wrong;
	if (!can_draw_between() || between_stats.steps == seen)
		return;
	seen = between_stats.steps;
	const uint8_t *mine = draw_between(1, 1, false)->pixels, *own = game_screen->pixels;
	int differ = 0;
	for (int y = 0; y < 184; y++)
		for (int x = 24; x < 288; x++)
		{
			// Lava, water, ice and blur mix in the picture before, which isn't the same here. So their
			// brightness may be 2 of 16 steps off, which nobody sees.
			const int a = mine[y * 320 + x], b = own[y * 320 + x];
			differ += anySmoothies ? a >> 4 != b >> 4 || abs((a & 15) - (b & 15)) > 2 : a != b;
		}
	steps++;
	if (differ > (anySmoothies ? 500 : 250) && wrong++ < 5)
		printf("error: %d pixels of a repeated step differ\n", differ);
	if (steps % 500 == 0)
		printf("%d steps repeated, %d wrong, %d operations in this one\n", steps, wrong, operations_noted());
}

void platform_show(const uint8_t *pixels, const uint32_t *palette)
{
	check_overlay();
	if (picture_between != NULL)
	{
		between_shown++;
		return;
	}
	if (panel_smooth)
		check_step();
	static int cheat = -1;
	if (cheat < 0)
		cheat = getenv("CHEAT") != NULL;
	if (cheat)
		youAreCheating = true;
	if (hashes != NULL && !picture_repeated)
	{
		uint16_t colours[256];
		for (int i = 0; i < 256; i++)
			colours[i] = palette[i];
		log_frame(hashes, pixels, colours);
	}
	static uint32_t next_dump;
	const uint32_t ms = now_us / 1000;
	if (dump_every > 0 && ms >= dump_from && ms <= dump_to && ms >= next_dump)
	{
		dump(pixels, palette);
		next_dump = ms + dump_every;
	}
	if (picture_repeated)
		return;  // the original has no such frames
	frame_number++;
	advance(frame_cost_us);
}

// ---------------------------------------------------------------- audio

int platform_audio_rate(void) { return atoi(setting("RATE", "44100")); }
bool platform_audio_start(AudioCallback callback) { audio = callback; sound_done = now_us * platform_audio_rate() / 1000000; return true; }
void platform_audio_stop(void) { audio = NULL; }
void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}

// ---------------------------------------------------------------- controls and files

void platform_read_controls(Controls controls[2]) { memcpy(controls, state, sizeof(state)); }
void platform_read_touches(Touch touches[FINGERS]) { memcpy(touches, touched, sizeof(touched)); }
const char *platform_save_dir(void) { return setting("SAVES", "."); }

int main(int argc, char *argv[])
{
	now_us = strtoull(setting("START", "0"), NULL, 10) * 1000;
	end_us = now_us + strtoull(setting("END", "120000"), NULL, 10) * 1000;
	dump_from = atoi(setting("DUMP_FROM", "0"));
	dump_to = strtoul(setting("DUMP_TO", "4294967295"), NULL, 10);
	dump_every = atoi(setting("DUMP_EVERY", "0"));
	out_dir = setting("OUT", ".");
	frame_cost_us = atoi(setting("FRAME_COST", "1000"));
	if (getenv("SCRIPT") != NULL)
		load_script(getenv("SCRIPT"));
	if (getenv("HASHES") != NULL)
		hashes = strcmp(getenv("HASHES"), "-") == 0 ? stdout : fopen(getenv("HASHES"), "w");
	show_every_picture = hashes != NULL;  // the original sends them all
	if (getenv("WAVE") != NULL)
		wave = fopen(getenv("WAVE"), "wb");  // raw 16-bit mono
	platform_demo_seed = atoi(setting("DEMO_SEED", "0"));
	if (getenv("SMOOTH") != NULL)
		panel_smooth = true, between_limit = atoi(getenv("SMOOTH"));
	run_script();
	if (getenv("ASK") != NULL)
	{
		const char *option = platform_ask_option();
		printf("option: '%s'\n", option);
		argv[argc++] = (char *)option;
	}
	return tyrian_main(argc, argv);
}
