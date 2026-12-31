// TyrianBox: pictures between two steps of a level, so that the panel shows a new one at every refresh.
//
// The original counts time in units of 14.4 ms, one refresh of a DOS monitor, and moves everything
// once in 2 to 5 of them, depending on the game speed. While a level draws a step, every drawing
// operation is noted. Then they are repeated on a spare picture, with everything on the way from its
// last place to its new one. The game's own pictures, its logic and its random numbers don't change.

#ifndef BETWEEN_H
#define BETWEEN_H

#include "opentyr.h"
#include "SDL.h"

enum
{
	OP_SPRITE2, OP_SPRITE2_BLEND, OP_SPRITE2_DARKEN, OP_SPRITE2_FILTER,
	OP_SPRITE, OP_SPRITE_BLEND, OP_SPRITE_HV_UNSAFE, OP_SPRITE_HV, OP_SPRITE_HV_BLEND, OP_SPRITE_DARK,
	OP_RECTANGLE, OP_FRAME, OP_BRIGHT, OP_SHADE, OP_CLEAR,
	OP_BACKGROUND_1, OP_BACKGROUND_2, OP_BACKGROUND_2_BLEND, OP_BACKGROUND_3,
	OP_STARS, OP_SUPERPIXELS,
	OP_LAVA, OP_WATER, OP_ICED, OP_BLUR, OP_DARKEN, OP_TINT, OP_BRIGHTNESS,
	OPS
};

// Whom the next operations belong to. That is how they are found again in the last step.
enum { NOBODY = 0, A_PLAYER = 1, AN_ENEMY = 10, A_SHOT = 200, AN_ENEMY_SHOT = 400, AN_EXPLOSION = 600, OWNERS = 1000 };
extern int drawn_by;

extern bool noting;  // only call note() then, so that it costs nothing otherwise
void note(int op, SDL_Surface *surface, int x, int y, const void *data, int a, int b, int c);

void begin_level(void);
void begin_step(void);
void end_step(void);

// Shows the pictures between the last step and this one, then waits until this one is due. Returns
// false if it did neither, because the panel or the game speed doesn't fit. compose() copies a
// level's picture to the screen.
bool show_between(void (*compose)(SDL_Surface *picture));

// For tests
bool can_draw_between(void);
int operations_noted(void);
SDL_Surface *draw_between(int part, int parts, bool round_up);

#endif
