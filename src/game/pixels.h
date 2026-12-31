// TyrianBox: several pixels at a time, for the drawing that takes longest. The results are exactly
// the original's. A pixel's low half is its brightness, its high half the colour.

#ifndef PIXELS_H
#define PIXELS_H

#include "SDL_types.h"

#include <string.h>

// The small functions below must never become calls, because they run for every pixel
#define INLINE static inline __attribute__((always_inline))

INLINE Uint32 load4(const Uint8 *p) { Uint32 v; memcpy(&v, p, 4); return v; }
INLINE void store4(Uint8 *p, Uint32 v) { memcpy(p, &v, 4); }
INLINE Uint32 load2(const Uint8 *p) { Uint16 v; memcpy(&v, p, 2); return v; }
INLINE void store2(Uint8 *p, Uint32 v) { const Uint16 low = v; memcpy(p, &low, 2); }

// 0xFF for each pixel that isn't 0
INLINE Uint32 opaque4(Uint32 v)
{
	const Uint32 high = (((v & 0x7F7F7F7F) + 0x7F7F7F7F) | v) & 0x80808080;
	return (high << 1) - (high >> 7);
}

// The colours of the first, and the average brightness of both
INLINE Uint32 mix4(Uint32 colours, Uint32 a, Uint32 b)
{
	return (colours & 0xF0F0F0F0) | ((((a & 0x0F0F0F0F) + (b & 0x0F0F0F0F)) >> 1) & 0x0F0F0F0F);
}

#endif
