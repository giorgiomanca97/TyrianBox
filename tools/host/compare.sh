#!/bin/bash
# Runs the original PC game and the port with the same simulated clock and the same button
# presses, and compares every frame. Needs tools/pc-reference/run.sh to have run once.
#
#   wsl bash tools/host/compare.sh [script ...]
#
# The scripts are in tools/host/scripts, "none" lets the demos play. They run at the same
# time. END sets how many simulated milliseconds to play.
set -e
cd "$(dirname "$0")/../.."
reference=build/pc-reference/src
work=build/compare
mkdir -p $work/obj $work/original

wraps=$(grep -oE '__wrap_[A-Za-z_]+' tools/host/original.c | sort -u | sed 's/__wrap_/-Wl,--wrap=/')
# As in the port, two-player games start with the two joysticks, not with keyboard and mouse, and
# the menu Players doesn't list the network game
mkdir -p $work/src
sed 's/inputDevice\[0\] = 1;/inputDevice[0] = 3;/; s/inputDevice\[1\] = 2;/inputDevice[1] = 4;/' $reference/src/tyrian2.c > $work/src/tyrian2.new
sed 's/menuItemsCount = COUNTOF(gameplay_name) - 1;/menuItemsCount = COUNTOF(gameplay_name) - 2;/' $reference/src/menus.c > $work/src/menus.new
for name in tyrian2 menus; do
	cmp -s $work/src/$name.new $work/src/$name.c || cp $work/src/$name.new $work/src/$name.c
done

cat > $work/Makefile <<MAKE
SRC := \$(filter-out %/tyrian2.c %/menus.c,\$(wildcard $reference/src/*.c)) $work/src/tyrian2.c $work/src/menus.c tools/host/original.c
OBJ := \$(patsubst %.c,$work/obj/%.o,\$(notdir \$(SRC)))
VPATH := $work/src $reference/src tools/host
$work/original/game: \$(OBJ)
	gcc \$^ $(echo $wraps) \$\$(pkg-config sdl2 --libs) -lm -o \$@
$work/obj/%.o: %.c
	gcc -std=gnu11 -O1 -w -DNDEBUG -DTARGET_UNIX -DTYRIAN_DIR='"/data"' -DOPENTYRIAN_VERSION='"TyrianBox"' -I$reference/src \$\$(pkg-config sdl2 --cflags) -MMD -c \$< -o \$@
-include \$(OBJ:.o=.d)
MAKE
make -s -j -f $work/Makefile
BUILD_ONLY=1 bash tools/host/run.sh

# Both start with two joysticks in analog mode, assigned to the two players
compare() {
	local at="$PWD/$work/$1" side
	rm -rf "$at"
	for side in original port; do
		mkdir -p "$at/$side/opentyrian2000"
		cp tools/host/settings/* "$at/$side/opentyrian2000"
	done
	export SEED="${SEED:-1}" END="${END:-300000}" ASAN_OPTIONS=detect_leaks=0 OUT="$at"
	[ "$1" != none ] && export SCRIPT="$PWD/tools/host/scripts/$1.txt"
	XDG_CONFIG_HOME="$at/original" HASHES=$at/original.txt WAVE=$at/original.raw SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
		$work/original/game --data="$PWD/data/tyrian2000" --no-xmas > $at/original.log 2>&1 &
	SAVES="$at/port/opentyrian2000" HASHES=$at/port.txt WAVE=$at/port.raw \
		build/host/tyrianbox --data=data/tyrian2000 --no-xmas > $at/port.log 2>&1 || true
	wait
	echo "$1: $(python3 tools/host/compare.py $at/original.txt $at/port.txt; python3 tools/host/compare-sound.py $at/original.raw $at/port.raw)"
}
for name in "${@:-none}"; do
	(compare "$name") &
done
wait
