#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds BriansSoftwareWatchOS with the BriansWatch device layer inside it, using
# WatchOS's own build script. Result: build/brianswatch.elf and .bin.
# Works in its own download, build/watchos; any other copy you have is not touched.
set -euo pipefail
cd "$(dirname "$0")/.."

OS_REV=acd63c25fea86765e074013a28d43d25decdc13e   # v1.2.0
OS_URL=${OS_URL:-https://github.com/bcroner/BriansSoftwareWatchOS}

W=build/watchos
[ -d "$W/.git" ] || git clone -q "$OS_URL" "$W"
git -C "$W" cat-file -e "$OS_REV^{commit}" 2>/dev/null || git -C "$W" fetch -q origin
git -C "$W" checkout -qf "$OS_REV"
git -C "$W" submodule update -q --init
git -C "$W" apply ../../port/watchos.patch

# WatchOS's script passes EXTRA_CFLAGS to the compiler, so our sources can go there too.
# It runs from inside build/watchos.
extra="-I../../include -I../../port"
for f in src/*.c port/*.c; do extra="$extra ../../$f"; done
SHARED_DIR=deps/BriansSoftwareNet EXTRA_CFLAGS="$extra ${EXTRA_CFLAGS:-}" "$W/scripts/build_watch_image.sh"
cp "$W/build/bwatchos.elf" build/brianswatch.elf
cp "$W/build/bwatchos.bin" build/brianswatch.bin
echo "Built build/brianswatch.elf and build/brianswatch.bin"
