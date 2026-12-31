#!/usr/bin/env bash
# Builds the original OpenTyrian2000, lets its demo play without a window, and
# saves frames as PNG files to compare with the GIGA.
#
# From the repository folder in PowerShell:  wsl bash tools/pc-reference/run.sh [seconds]
#
# The demo starts after about 30 seconds on the title screen, so the default is
# 60 seconds. Set DUMP_EVERY to save every n-th frame (default 100).
# Needs: build-essential git pkg-config python3 libsdl2-dev
set -euo pipefail

seconds=${1:-60}

commit=aad5aca01af139c0b089237c38ef765f7a84355d
data_url=https://www.camanis.net/tyrian/tyrian2000.zip
data_sha256=348bc76e73514e452279b8730cf217daf0f70a282f07b6b94af653d87e921667

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd "$here/../.." && pwd)
work=$repo/build/pc-reference
data=$repo/data/tyrian2000
mkdir -p "$work" "$repo/data"

# Game data (freeware, not redistributed here)
if [ ! -f "$data/tyrian1.lvl" ]; then
    python3 - "$data_url" "$work/tyrian2000.zip" <<'EOF'
import sys, urllib.request
urllib.request.urlretrieve(sys.argv[1], sys.argv[2])
EOF
    echo "$data_sha256  $work/tyrian2000.zip" | sha256sum --check --quiet
    python3 -m zipfile -e "$work/tyrian2000.zip" "$repo/data"
fi

# Original game at the pinned commit, plus the frame dump
src=$work/src
if [ ! -d "$src/.git" ]; then
    git init -q "$src"
fi
if ! git -C "$src" cat-file -e "$commit^{commit}" 2>/dev/null; then
    git -C "$src" fetch -q --depth 1 https://github.com/KScl/opentyrian2000 "$commit"
fi
git -C "$src" -c advice.detachedHead=false checkout -q -f "$commit"
git -C "$src" apply "$here/frame-dump.patch"
make -C "$src" -j"$(nproc)" --no-print-directory WITH_NETWORK=false > "$work/build.log" 2>&1 ||
    { tail -n 30 "$work/build.log"; exit 1; }

# Run it. The config folder stays inside build/ so that no real save is touched.
frames=$work/frames
rm -rf "$frames"
mkdir -p "$frames"
status=0
XDG_CONFIG_HOME=$work/config DUMP_DIR=$frames SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    timeout "$seconds" "$src/opentyrian2000" --data="$data" --no-joystick --no-xmas \
    > "$work/run.log" 2>&1 || status=$?
if [ "$status" -ne 124 ]; then  # 124: stopped by timeout, as intended
    echo "The game stopped by itself (exit code $status):"
    tail -n 30 "$work/run.log"
    exit 1
fi

python3 "$here/ppm2png.py" "$frames"
grep '^frame ' "$work/run.log" | tail -n 1
