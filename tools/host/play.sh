#!/bin/bash
# Plays scripts from tools/host/scripts on the PC build, all at the same time, and saves the
# screens as PNG in build/host/<script>.
#
#   wsl bash tools/host/play.sh one-player two-player ...
#
# END and DUMP_EVERY as in run.sh. OPTIONS holds the game's options, by default --no-xmas.
cd "$(dirname "$0")/../.."
BUILD_ONLY=1 bash tools/host/run.sh || exit 1
for name in "$@"; do
	out=build/host/play/$name
	rm -rf "$out"
	mkdir -p "$out"
	(
		[ -d "tools/host/scripts/$name.saves" ] && cp "tools/host/scripts/$name.saves"/* "$out"
		SAVES=$out OUT=$out SCRIPT=tools/host/scripts/$name.txt WAVE=$out/sound.raw DUMP_EVERY=${DUMP_EVERY:-2500} \
			bash tools/host/run.sh ${OPTIONS---no-xmas} > "$out/log.txt" 2>&1
		echo "$name: $(grep -E 'runtime error|ERROR|exit|end:' "$out/log.txt" | head -3)"
		python3 tools/pc-reference/ppm2png.py "$out" > /dev/null
	) &
done
wait
