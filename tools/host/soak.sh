#!/bin/bash
# Lets the unattended box run for simulated days on the PC, to find memory leaks and needless
# writes to the flash. The hours are given as arguments and run at the same time.
#
#   wsl bash tools/host/soak.sh 1 6 24
#
# Memory in use must stay the same however long it runs, and so must the number of saves.
# "wrap" runs through the moment, after 49.7 days, when the milliseconds start again at 0.
cd "$(dirname "$0")/../.."
mkdir -p build/soak
gcc -std=gnu11 -O2 -funsigned-char -w src/game/*.c src/platform/sdl.c tools/host/host.c -lm -o build/soak/game \
	-Wl,--defsym=__sanitizer_print_stack_trace=abort || exit 1
for hours in "$@"; do
	(
		rm -rf "build/soak/$hours"
		mkdir -p "build/soak/$hours"
		export SAVES="build/soak/$hours" END=$((hours * 3600000)) START=0
		if [ "$hours" = wrap ]; then export START=4294000000 END=3600000; fi
		build/soak/game --data=data/tyrian2000 --no-xmas > "build/soak/$hours/log.txt" 2>&1
		echo "$hours h: $(tail -n 1 "build/soak/$hours/log.txt"), $(grep -c '^saved' "build/soak/$hours/log.txt") files saved, $(grep -c '^loaded demo' "build/soak/$hours/log.txt") demos"
	) &
done
wait
