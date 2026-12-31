// TyrianBox: byte order. Both the GIGA and the PC are little-endian.
#ifndef SDL_ENDIAN_H
#define SDL_ENDIAN_H

#include "SDL_types.h"

#define SDL_LIL_ENDIAN 1234
#define SDL_BIG_ENDIAN 4321
#define SDL_BYTEORDER SDL_LIL_ENDIAN

#define SDL_Swap16(x) ((Uint16)((Uint16)(x) << 8 | (Uint16)(x) >> 8))
#define SDL_SwapLE16(x) (x)
#define SDL_SwapLE32(x) (x)

#endif
