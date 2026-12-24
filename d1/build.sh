#!/usr/bin/env bash
# Dimmer 1 (SHDM-1) STM32F031x6 coprocessor firmware build.
# Toolchain: GNU Arm Embedded 10-2020-q4 (GCC 10.2.1), HAL F0 1.7.3, -Og (docs/D1.md).
# Uses no reference image or previous build output.
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
export PATH="$PWD/../toolchain/bin:$PATH"
cc=arm-none-eabi-gcc
test "$("$cc" -dumpfullversion)" = 10.2.1
build=$(mktemp -d "$PWD/.tmp-build.XXXXXXXX")
trap '[ -n "${KEEP_BUILD:-}" ] || rm -rf "$build"' EXIT
. ./sources.sh
objects=()
for f in "${sources[@]}"; do
    obj="$build/$(basename "${f%.*}").o"
    "$cc" "${opts[@]}" $(src_flags "$f") -c "$f" -o "$obj"
    objects+=("$obj")
done
"$cc" "${arch[@]}" -T STM32F031X6_FLASH.ld --specs=nosys.specs -Wl,-Map="$build/firmware.map" -Wl,--gc-sections -static --specs=nano.specs \
  "${objects[@]}" -Wl,--start-group -lc -lm -Wl,--end-group -o "$build/firmware.elf"
arm-none-eabi-objcopy -O binary "$build/firmware.elf" "$build/firmware.bin"
arm-none-eabi-nm -nS "$build/firmware.elf" > "$build/symbols.txt"
mkdir -p build
cp "$build"/{firmware.elf,firmware.map,firmware.bin,symbols.txt} build/
wc -c build/firmware.bin
sha256sum build/firmware.bin
