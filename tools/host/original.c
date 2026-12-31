// Linked into the unported PC game by compare.sh. Replaces its clock, joysticks and screen
// with the simulated ones of the port's test build, so that both must draw the same frames.

#define PLATFORM_IMPLEMENTATION
#include "script.h"

#include "SDL.h"
#include "palette.h"
#include "video.h"

#include <time.h>

static FILE *hashes, *wave;
static SDL_AudioCallback audio;
static uint64_t sound_done;  // samples

static void advance(uint64_t us)
{
	static uint64_t end_us;
	if (end_us == 0)
	{
		end_us = strtoull(setting("END", "120000"), NULL, 10) * 1000;
		hashes = fopen(getenv("HASHES"), "w");
		if (getenv("SCRIPT") != NULL)
			load_script(getenv("SCRIPT"));
	}
	now_us += us;
	while (audio != NULL && (sound_done + 256) * 1000000 / 44100 <= now_us)
	{
		int16_t block[256];
		audio(NULL, (Uint8 *)block, sizeof(block));
		sound_done += 256;
		if (wave != NULL)
			fwrite(block, 2, 256, wave);
	}
	run_script();
	if (now_us >= end_us)
	{
		printf("end: %.1f s simulated, %d frames\n", now_us / 1e6, frame_number);
		fflush(NULL);
		_exit(0);
	}
}

Uint32 __wrap_SDL_GetTicks(void) { return now_us / 1000; }
void __wrap_SDL_Delay(Uint32 ms) { advance((ms > 0 ? ms : 1) * 1000ull); }
time_t __wrap_time(time_t *t) { (void)t; return atoi(setting("SEED", "1")); }

void __wrap_JE_showVGA(void)
{
	uint16_t colours[256];
	advance(0);
	for (int i = 0; i < 256; i++)
		colours[i] = (rgb_palette[i] >> 19 & 31) << 11 | (rgb_palette[i] >> 10 & 63) << 5 | (rgb_palette[i] >> 3 & 31);
	log_frame(hashes, VGAScreen->pixels, colours);
	frame_number++;
	advance(atoi(setting("FRAME_COST", "1000")));
}

SDL_AudioDeviceID __wrap_SDL_OpenAudioDevice(const char *device, int capture, const SDL_AudioSpec *ask, SDL_AudioSpec *got, int changes)
{
	(void)device, (void)capture, (void)changes;
	*got = *ask;
	audio = ask->callback;
	sound_done = now_us * 44100 / 1000000;
	if (getenv("WAVE") != NULL)
		wave = fopen(getenv("WAVE"), "wb");
	return 2;
}
void __wrap_SDL_PauseAudioDevice(SDL_AudioDeviceID device, int pause) { (void)device, (void)pause; }
void __wrap_SDL_LockAudioDevice(SDL_AudioDeviceID device) { (void)device; }
void __wrap_SDL_UnlockAudioDevice(SDL_AudioDeviceID device) { (void)device; }
void __wrap_SDL_CloseAudioDevice(SDL_AudioDeviceID device) { (void)device; audio = NULL; }

int __wrap_SDL_NumJoysticks(void) { return 2; }
SDL_Joystick *__wrap_SDL_JoystickOpen(int index) { return (SDL_Joystick *)&state[index]; }
const char *__wrap_SDL_JoystickName(SDL_Joystick *j) { return j == (SDL_Joystick *)&state[0] ? "Player 1" : "Player 2"; }
int __wrap_SDL_JoystickNumAxes(SDL_Joystick *j) { (void)j; return 2; }
int __wrap_SDL_JoystickNumButtons(SDL_Joystick *j) { (void)j; return PLATFORM_BUTTONS; }
int __wrap_SDL_JoystickNumHats(SDL_Joystick *j) { (void)j; return 1; }
void __wrap_SDL_JoystickUpdate(void) {}
Sint16 __wrap_SDL_JoystickGetAxis(SDL_Joystick *j, int axis) { return axis == 0 ? ((Controls *)j)->x : ((Controls *)j)->y; }
Uint8 __wrap_SDL_JoystickGetButton(SDL_Joystick *j, int button) { return ((Controls *)j)->button[button]; }
Uint8 __wrap_SDL_JoystickGetHat(SDL_Joystick *j, int hat)
{
	(void)hat;
	const Controls *c = (Controls *)j;
	return (c->up ? SDL_HAT_UP : 0) | (c->right ? SDL_HAT_RIGHT : 0) | (c->down ? SDL_HAT_DOWN : 0) | (c->left ? SDL_HAT_LEFT : 0);
}
