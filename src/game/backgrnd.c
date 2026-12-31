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
#include "backgrnd.h"

#include "config.h"
#include "mtrand.h"
#include "opentyr.h"
#include "pixels.h"
#include "varz.h"
#include "video.h"

#include <assert.h>

/*Special Background 2 and Background 3*/

/*Back Pos 3*/
JE_word backPos, backPos2, backPos3;
JE_word backMove, backMove2, backMove3;

/*Main Maps*/
JE_word mapX, mapY, mapX2, mapX3, mapY2, mapY3;
JE_byte **mapYPos, **mapY2Pos, **mapY3Pos;
JE_word mapXPos, oldMapXOfs, mapXOfs, mapX2Ofs, mapX2Pos, mapX3Pos, oldMapX3Ofs, mapX3Ofs, tempMapXOfs;
intptr_t mapXbpPos, mapX2bpPos, mapX3bpPos;
JE_byte map1YDelay, map1YDelayMax, map2YDelay, map2YDelayMax;

JE_boolean  anySmoothies;
JE_byte     smoothie_data[9]; /* [1..9] */

// Every pixel gets one step darker if its brightness is above a limit. That is the low half of a
// quarter of its position, plus the pixel two to the left, plus the one above to the right.
void JE_darkenBackground(JE_word neat)  /* wild detail level */
{
	if (noting)
		note(OP_DARKEN, VGAScreen, 0, 0, NULL, neat, 0, 0);

	static Uint8 positions[64 + 264];  // they repeat after 64 pixels
	static const Uint8 nothing[264];
	if (positions[1] == 0)
		for (int i = 0; i < (int)COUNTOF(positions); i++)
			positions[i] = (-i >> 2) & 0x0f;

	const int pitch = VGAScreen->pitch;
	Uint8 *s = (Uint8 *)VGAScreen->pixels + 24;

	for (int y = 0; y < 184; y++, s += pitch)
	{
		const Uint8 *const position = positions + ((neat - y - 80) & 63);
		const Uint8 *const above = y == 0 ? nothing : s - pitch + 1;
		Uint32 left = load2(s - 2);
		for (int x = 0; x < 264; x += 2)
		{
			const Uint32 pixels = load2(s + x);
			const Uint32 limit = (load2(position + x) + (left & 0x0F0F) + (load2(above + x) & 0x0F0F)) & 0x0F0F;
			left = pixels - (~(((limit | 0x1010) - (pixels & 0x0F0F)) >> 4) & 0x0101);
			store2(s + x, left);
		}
	}
}

// x is less than 24, so every line of the tiles is either outside or fits completely
INLINE void blit_tiles(SDL_Surface *surface, int x, int y, Uint8 **map, bool blend)
{
	assert(surface->format->BitsPerPixel == 8 && x >= 0 && x < 24);

	const int pitch = surface->pitch, from = MAX(0, -y), to = MIN(28, surface->h - y);

	for (int tile = 0; tile < 12; tile++)
	{
		if (map[tile] == NULL)
			continue;

		const Uint8 *data = map[tile] + from * 24;
		Uint8 *pixels = (Uint8 *)surface->pixels + (y + from) * pitch + x + tile * 24;

		for (int row = from; row < to; row++, pixels += pitch)
		{
			for (int i = 0; i < 24; i += 4, data += 4)
			{
				const Uint32 new = load4(data), opaque = opaque4(new);
				if (opaque == 0)
					continue;
				const Uint32 old = blend || opaque != 0xFFFFFFFF ? load4(pixels + i) : 0;
				store4(pixels + i, ((blend ? mix4(new, new, old) : new) & opaque) | (old & ~opaque));
			}
		}
	}
}

void blit_background_row(SDL_Surface *surface, int x, int y, Uint8 **map)
{
	blit_tiles(surface, x, y, map, false);
}

void blit_background_row_blend(SDL_Surface *surface, int x, int y, Uint8 **map)
{
	blit_tiles(surface, x, y, map, true);
}

void draw_background_1(SDL_Surface *surface)
{
	if (noting)
		note(OP_BACKGROUND_1, surface, mapXPos + 24 * (1 - mapXbpPos), backPos, mapYPos, 0, 0, 0);

	SDL_FillRect(surface, NULL, 0);
	
	Uint8 **map = (Uint8 **)mapYPos + mapXbpPos - 12;
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row(surface, mapXPos, (i * 28) + backPos, map);
		
		map += 14;
	}
}

void draw_background_2(SDL_Surface *surface)
{
	if (map2YDelayMax > 1 && backMove2 < 2)
		backMove2 = (map2YDelay == 1) ? 1 : 0;
	
	if (background2 != 0)
	{
		// water effect combines background 1 and 2 by synchronizing the x coordinate
		int x = smoothies[1] ? mapXPos : mapX2Pos;
		
		Uint8 **map = (Uint8 **)mapY2Pos + (smoothies[1] ? mapXbpPos : mapX2bpPos) - 12;

		if (noting)
			note(OP_BACKGROUND_2, surface, x + 24 * (1 - (smoothies[1] ? mapXbpPos : mapX2bpPos)), backPos2, mapY2Pos, 0, 0, 0);
		
		for (int i = -1; i < 7; i++)
		{
			blit_background_row(surface, x, (i * 28) + backPos2, map);
			
			map += 14;
		}
	}
	
	/*Set Movement of background*/
	if (--map2YDelay == 0)
	{
		map2YDelay = map2YDelayMax;
		
		backPos2 += backMove2;
		
		if (backPos2 >  27)
		{
			backPos2 -= 28;
			mapY2--;
			mapY2Pos -= 14;  /*Map Width*/
		}
	}
}

void draw_background_2_blend(SDL_Surface *surface)
{
	if (map2YDelayMax > 1 && backMove2 < 2)
		backMove2 = (map2YDelay == 1) ? 1 : 0;
	
	Uint8 **map = (Uint8 **)mapY2Pos + mapX2bpPos - 12;

	if (noting)
		note(OP_BACKGROUND_2_BLEND, surface, mapX2Pos + 24 * (1 - mapX2bpPos), backPos2, mapY2Pos, 0, 0, 0);
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row_blend(surface, mapX2Pos, (i * 28) + backPos2, map);
		
		map += 14;
	}
	
	/*Set Movement of background*/
	if (--map2YDelay == 0)
	{
		map2YDelay = map2YDelayMax;
		
		backPos2 += backMove2;
		
		if (backPos2 >  27)
		{
			backPos2 -= 28;
			mapY2--;
			mapY2Pos -= 14;  /*Map Width*/
		}
	}
}

void draw_background_3(SDL_Surface *surface)
{
	/* Movement of background */
	backPos3 += backMove3;
	
	if (backPos3 > 27)
	{
		backPos3 -= 28;
		mapY3--;
		mapY3Pos -= 15;   /*Map Width*/
	}
	
	Uint8 **map = (Uint8 **)mapY3Pos + mapX3bpPos - 12;

	if (noting)
		note(OP_BACKGROUND_3, surface, mapX3Pos + 24 * (1 - mapX3bpPos), backPos3, mapY3Pos, 0, 0, 0);
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row(surface, mapX3Pos, (i * 28) + backPos3, map);
		
		map += 15;
	}
}

void tint_screen(JE_shortint col)
{
	if (noting)
		note(OP_TINT, VGAScreen, 0, 0, NULL, 0, col, 0);

	const Uint32 colour = (col & 0x0f) * 0x10101010u;
	Uint8 *s = (Uint8 *)VGAScreen->pixels + 24;

	for (int y = 0; y < 184; y++, s += VGAScreen->pitch)
		for (int x = 0; x < 264; x += 4)
			store4(s + x, colour | (load4(s + x) & 0x0F0F0F0F));
}

void brighten_screen(JE_shortint int_)
{
	if (noting)
		note(OP_BRIGHTNESS, VGAScreen, 0, 0, NULL, 0, int_, 0);

	Uint8 brighter[256];
	for (int i = 0; i < 256; i++)
	{
		const unsigned int temp = (i & 0x0f) + int_;
		brighter[i] = (i & 0xf0) | (temp >= 0x1f ? 0 : (temp >= 0x0f ? 0x0f : temp));
	}

	const int pitch = VGAScreen->pitch;
	Uint8 *s = (Uint8 *)VGAScreen->pixels + 24;

	for (int y = 0; y < 184; y++, s += pitch)
		for (int x = 0; x < 264; x++)
			s[x] = brighter[s[x]];
}

void JE_filterScreen(JE_shortint col, JE_shortint int_)
{
	if (filterFade)
	{
		levelBrightness += levelBrightnessChg;
		if ((filterFadeStart && levelBrightness < -14) || levelBrightness > 14)
		{
			levelBrightnessChg = -levelBrightnessChg;
			filterFadeStart = false;
			levelFilter = levelFilterNew;
		}
		if (!filterFadeStart && levelBrightness == 0)
		{
			filterFade = false;
			levelBrightness = -99;
		}
	}
	
	if (col != -99 && filtrationAvail)
		tint_screen(col);

	if (int_ != -99 && explosionTransparent)
		brighten_screen(int_);
}

void JE_checkSmoothies(void)
{
	anySmoothies = (processorType > 2 && (smoothies[1-1] || smoothies[2-1])) || (processorType > 1 && (smoothies[3-1] || smoothies[4-1] || smoothies[5-1]));
}

void lava_filter(SDL_Surface *dst, SDL_Surface *src)
{
	if (noting)
		note(OP_LAVA, dst, 0, 0, NULL, src != game_screen, 0, 0);

	assert(src->format->BitsPerPixel == 8 && dst->format->BitsPerPixel == 8);
	
	/* we don't need to check for over-reading the pixel surfaces since we only
	 * read from the top 185+1 scanlines, and there should be 320 */
	
	const int dst_pitch = dst->pitch;
	Uint8 *dst_pixel = (Uint8 *)dst->pixels + (185 * dst_pitch);
	const Uint8 * const dst_pixel_ll = (Uint8 *)dst->pixels;  // lower limit
	
	const int src_pitch = src->pitch;
	const Uint8 *src_pixel = (Uint8 *)src->pixels + (185 * src->pitch);
	const Uint8 * const src_pixel_ll = (Uint8 *)src->pixels;  // lower limit
	
	int w = 320 * 185 - 1;
	
	for (int y = 185 - 1; y >= 0; --y)
	{
		dst_pixel -= (dst_pitch - 320);  // in case pitch is not 320
		src_pixel -= (src_pitch - 320);  // in case pitch is not 320
		
		for (int x = 320 - 1; x >= 0; x -= 8)
		{
			int waver = abs(((w >> 9) & 0x0f) - 8) - 1;
			w -= 8;
			
			if (y > 0)  // TyrianBox: the pixels of a line don't depend on each other
			{
				dst_pixel -= 8;
				src_pixel -= 8;
				for (int i = 0; i < 8; i += 4)
				{
					const Uint32 sum = (load4(src_pixel + waver + i) & 0x0F0F0F0F) * 2
						+ (load4(dst_pixel + waver + dst_pitch + i) & 0x0F0F0F0F)
						+ (load4(dst_pixel + waver - dst_pitch + i) & 0x0F0F0F0F);
					store4(dst_pixel + i, ((sum >> 2) & 0x0F0F0F0F) | 0x70707070);
				}
				continue;
			}

			for (int xi = 8 - 1; xi >= 0; --xi)
			{
				--dst_pixel;
				--src_pixel;
				
				// value is average value of source pixel (2x), destination pixel above, and destination pixel below (all with waver)
				// hue is red
				Uint8 value = 0;
				
				if (src_pixel + waver >= src_pixel_ll)
					value += (*(src_pixel + waver) & 0x0f) * 2;
				value += *(dst_pixel + waver + dst_pitch) & 0x0f;
				if (dst_pixel + waver - dst_pitch >= dst_pixel_ll)
					value += *(dst_pixel + waver - dst_pitch) & 0x0f;
				
				*dst_pixel = (value / 4) | 0x70;
			}
		}
	}
}

void water_filter(SDL_Surface *dst, SDL_Surface *src)
{
	if (noting)
		note(OP_WATER, dst, 0, 0, NULL, src != game_screen, 0, 0);

	assert(src->format->BitsPerPixel == 8 && dst->format->BitsPerPixel == 8);
	
	Uint8 hue = smoothie_data[1] << 4;
	
	/* we don't need to check for over-reading the pixel surfaces since we only
	 * read from the top 185+1 scanlines, and there should be 320 */
	
	const int dst_pitch = dst->pitch;
	Uint8 *dst_pixel = (Uint8 *)dst->pixels + (185 * dst_pitch);
	
	const Uint8 *src_pixel = (Uint8 *)src->pixels + (185 * src->pitch);
	
	int w = 320 * 185 - 1;
	
	for (int y = 185 - 1; y >= 0; --y)
	{
		dst_pixel -= (dst_pitch - 320);  // in case pitch is not 320
		src_pixel -= (src->pitch - 320);  // in case pitch is not 320
		
		for (int x = 320 - 1; x >= 0; x -= 8)
		{
			int waver = abs(((w >> 10) & 0x07) - 4) - 1;
			w -= 8;
			
			dst_pixel -= 8;
			src_pixel -= 8;

			// pixel is copied from source if not blue
			// otherwise, value is average of value of source pixel and destination pixel below (with waver)
			for (int i = 0; i < 8; i += 4)
			{
				const Uint32 from = load4(src_pixel + i), blue = opaque4(from & 0x30303030);
				store4(dst_pixel + i, (from & ~blue) | (mix4(hue * 0x01010101u, from, load4(dst_pixel + waver + dst_pitch + i)) & blue));
			}
		}
	}
}

void iced_blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	if (noting)
		note(OP_ICED, dst, 0, 0, NULL, src != game_screen, 0, 0);

	assert(src->format->BitsPerPixel == 8 && dst->format->BitsPerPixel == 8);
	
	Uint8 *dst_pixel = dst->pixels;
	const Uint8 *src_pixel = src->pixels;
	
	for (int y = 0; y < 184; ++y)
	{
		for (int x = 0; x < 320; x += 4, dst_pixel += 4, src_pixel += 4)
		{
			// value is average value of source pixel and destination pixel
			// hue is icy blue

			const Uint32 from = load4(src_pixel);
			store4(dst_pixel, mix4(0x80808080, from, load4(dst_pixel)));
		}

		dst_pixel += (dst->pitch - 320);  // in case pitch is not 320
		src_pixel += (src->pitch - 320);  // in case pitch is not 320
	}
}

void blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	if (noting)
		note(OP_BLUR, dst, 0, 0, NULL, src != game_screen, 0, 0);

	assert(src->format->BitsPerPixel == 8 && dst->format->BitsPerPixel == 8);
	
	Uint8 *dst_pixel = dst->pixels;
	const Uint8 *src_pixel = src->pixels;
	
	for (int y = 0; y < 184; ++y)
	{
		for (int x = 0; x < 320; x += 4, dst_pixel += 4, src_pixel += 4)
		{
			// value is average value of source pixel and destination pixel
			// hue is source pixel hue

			const Uint32 from = load4(src_pixel);
			store4(dst_pixel, mix4(from, from, load4(dst_pixel)));
		}

		dst_pixel += (dst->pitch - 320);  // in case pitch is not 320
		src_pixel += (src->pitch - 320);  // in case pitch is not 320
	}
}

/* Background Starfield */
typedef struct
{
	Uint8 color;
	JE_word position; // relies on overflow wrap-around
	int speed;
} StarfieldStar;

#define MAX_STARS 100
#define STARFIELD_HUE 0x90
static StarfieldStar starfield_stars[MAX_STARS];
int starfield_speed;

void initialize_starfield(void)
{
	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		starfield_stars[i].position = mt_rand() % 320 + mt_rand() % 200 * VGAScreen->pitch;
		starfield_stars[i].speed = mt_rand() % 3 + 2;
		starfield_stars[i].color = mt_rand() % 16 + STARFIELD_HUE;
	}
}

static void draw_star(SDL_Surface *surface, const StarfieldStar *star, JE_word position)
{
	Uint8 *p = (Uint8 *)surface->pixels;

	if (position < 177 * surface->pitch)
	{
		if (p[position] == 0)
			p[position] = star->color;

		// If star is bright enough, draw surrounding pixels
		if (star->color - 4 >= STARFIELD_HUE)
		{
			if (p[position + 1] == 0)
				p[position + 1] = star->color - 4;

			if (position > 0 && p[position - 1] == 0)
				p[position - 1] = star->color - 4;

			if (p[position + surface->pitch] == 0)
				p[position + surface->pitch] = star->color - 4;

			if (position >= surface->pitch && p[position - surface->pitch] == 0)
				p[position - surface->pitch] = star->color - 4;
		}
	}
}

void update_and_draw_starfield(SDL_Surface *surface, int move_speed)
{
	if (noting)
		note(OP_STARS, surface, move_speed, 0, NULL, 0, 0, 0);

	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		StarfieldStar* star = &starfield_stars[i];

		star->position += (star->speed + move_speed) * surface->pitch;

		draw_star(surface, star, star->position);
	}
}

void draw_starfield_between(SDL_Surface *surface, int move_speed, int part, int parts, int up)
{
	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		const int moved = starfield_stars[i].speed + move_speed;
		draw_star(surface, &starfield_stars[i], starfield_stars[i].position - (moved - (moved * part + up) / parts) * surface->pitch);
	}
}
