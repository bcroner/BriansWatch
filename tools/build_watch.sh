#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds BriansSoftwareWatchOS with the BriansWatch device layer inside it.
# Result: build/brianswatch.elf and .bin. Your own copy of WatchOS is not touched.
set -euo pipefail
cd "$(dirname "$0")/.."

OS_REV=83b51a3f3f4ba0e5c7379d15b59665e8742d09b2
NET_REV=d7932990bf442f39a8705d399fd0df22de59424a
OS_URL=${OS_URL:-https://github.com/bcroner/BriansSoftwareWatchOS}
NET_URL=${NET_URL:-https://github.com/bcroner/BriansSoftwareNet}

CC=${CC:-}
for c in aarch64-elf-gcc aarch64-none-elf-gcc aarch64-linux-gnu-gcc; do
    [ -n "$CC" ] || { command -v "$c" >/dev/null && CC=$c; } || true
done
[ -n "$CC" ] || { echo "No ARM64 compiler. macOS: brew install aarch64-elf-gcc. Ubuntu: apt install gcc-aarch64-linux-gnu" >&2; exit 1; }

W=build/watchos N=build/net
fetch() { [ -d "$3/.git" ] || git clone -q "$1" "$3"; git -C "$3" checkout -qf "$2"; }
fetch "$OS_URL" "$OS_REV" "$W"
fetch "$NET_URL" "$NET_REV" "$N"
git -C "$W" apply ../../port/watchos.patch

# The kernel runs with the memory unit and floating point off, hence the -m flags.
"$CC" -std=gnu17 -O1 -Wall -ffreestanding -fno-builtin -nostdlib -static -no-pie -fno-stack-protector \
    -mgeneral-regs-only -mstrict-align -mno-outline-atomics \
    -Wl,--no-warn-rwx-segments -Wl,--build-id=none \
    -Iinclude -Iport -I"$W/kernel" -I"$N/include" -T "$W/kernel/linker.ld" \
    "$W"/kernel/{boot.S,kernel.c,ramfb.c,virtio_kbd.c,virtio_net.c,net.c} "$W/ui/watch_shell.c" \
    "$N/src/bs_net.c" src/*.c port/bw_port.c -o build/brianswatch.elf
"${CC%gcc}objcopy" -O binary build/brianswatch.elf build/brianswatch.bin
echo "Built build/brianswatch.elf and build/brianswatch.bin with $CC"
