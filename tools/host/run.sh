#!/bin/bash
# Builds the ported game for the PC and runs it with a simulated clock, without a window.
#
#   wsl bash tools/host/run.sh [game options]
#
# Settings, as environment variables: END (stop after this many simulated ms), DUMP_EVERY,
# DUMP_FROM, DUMP_TO (save the screen as PPM, in ms), HASHES (file for one checksum per frame, or -
# to print them with the log),
# WAVE (file for the raw sound), SCRIPT (file with button presses), SEED, SAVES (folder), RATE,
# SMOOTH (as the panel at 69.6 Hz, with 0 to 2 as in the box's between command),
# ASK (type a DOS option first), DEMO_SEED (as the box's hash command), CHEAT, SKIP (see host.c).
# Results go to build/host.
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/host/obj build/host/saves "${OUT:=build/host/out}"
export OUT SAVES="${SAVES:-build/host/saves}"
CC="${CC:-gcc}"
FLAGS="-std=gnu11 -g -O1 -funsigned-char -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra
       -Wno-missing-field-initializers -Wno-unused-parameter -Wno-sign-compare -Wno-format-truncation"

cat > build/host/Makefile.$$ <<MAKE
SRC := \$(wildcard src/game/*.c) src/platform/sdl.c tools/host/host.c
OBJ := \$(patsubst %.c,build/host/obj/%.o,\$(notdir \$(SRC)))
VPATH := src/game src/platform tools/host
build/host/tyrianbox: \$(OBJ)
	$CC $(echo $FLAGS) \$^ -lm -o \$@
build/host/obj/%.o: %.c
	$CC $(echo $FLAGS) -MMD -c \$< -o \$@
-include \$(OBJ:.o=.d)
MAKE
# Several of these can run at the same time, so the file is replaced at once, and only if it changed
if cmp -s build/host/Makefile.$$ build/host/Makefile; then rm build/host/Makefile.$$; else mv build/host/Makefile.$$ build/host/Makefile; fi
make -s -j -f build/host/Makefile
[ -n "$BUILD_ONLY" ] && exit
ASAN_OPTIONS=detect_leaks=0 build/host/tyrianbox --data=data/tyrian2000 "$@"
