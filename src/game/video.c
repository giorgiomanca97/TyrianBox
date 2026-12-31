/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) 2007-2009  The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include "between.h"
#include "video.h"

#include "opentyr.h"
#include "palette.h"

#include <string.h>

// TyrianBox: the original's window, scalers and mouse mapping are gone. The platform
// doubles the picture, converts it with rgb_palette and shows it.

SDL_Surface *VGAScreen, *VGAScreenSeg;
SDL_Surface *VGAScreen2;
SDL_Surface *game_screen;

int screen_upside_down = 0;
int screen_brightness = 10;
int screen_dim = 5;

void init_video(void)
{
	VGAScreen = VGAScreenSeg = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	VGAScreen2 = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	game_screen = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);

	JE_clr256(VGAScreen);
}

void deinit_video(void)
{
	SDL_FreeSurface(VGAScreenSeg);
	SDL_FreeSurface(VGAScreen2);
	SDL_FreeSurface(game_screen);
}

void JE_clr256(SDL_Surface *screen)
{
	if (noting)
		note(OP_CLEAR, screen, 0, 0, NULL, 0, 0, 0);

	SDL_FillRect(screen, NULL, 0);
}

void JE_showVGA(void) 
{ 
	show_picture(VGAScreen->pixels, rgb_palette);
}
