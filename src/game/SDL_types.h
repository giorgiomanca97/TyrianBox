// TyrianBox: basic types, and the settings that the original build passes to the compiler.
// Every file of the game includes this first.
#ifndef SDL_TYPES_H
#define SDL_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#pragma GCC optimize("O3")  // the Arduino IDE optimizes for size
#endif

#ifndef NDEBUG
#define NDEBUG  // the game skips its intro logos in debug builds
#endif

#define TARGET_UNIX
#define TYRIAN_DIR "/data"
#define OPENTYRIAN_VERSION "TyrianBox"

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;

#include "../platform/platform.h"

#endif
