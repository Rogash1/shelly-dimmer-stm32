#!/usr/bin/env bash
# Verify the published (cleared) application sources function by function
# against the official stock image.
#
# usage: tools/verify_cleared.sh [STOCK_IMAGE.bin]
#
# Without an argument the image is downloaded from Shelly's official firmware
# server and verified by SHA-256 (esphome-shelly-dimmer/tools/extract_stock_firmware.py).
# The image is only read for comparison and is never stored in the repository
# or uploaded anywhere.  Every function marked "published: yes" in
# docs/FUNCTION_LICENSING.tsv that comes from Core/ must compile to bytes
# identical to the function at its reference address (relocated fields
# masked, call targets checked).
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
export PATH="$PWD/toolchain/bin:$PATH"
cc=arm-none-eabi-gcc
test "$("$cc" -dumpfullversion)" = 10.2.1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

ref=${1:-}
if [ -z "$ref" ]; then
    ref=$tmp/stm32_stock_3.111.bin
    python3 esphome-shelly-dimmer/tools/extract_stock_firmware.py --download -o "$ref" >/dev/null
fi
test "$(sha256sum "$ref" | cut -d' ' -f1)" = 2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5

h=vendor/stm32f0xx-hal-driver-1.7.3
d=vendor/cmsis-device-f0-2.3.4
c=vendor/cmsis-core-5.4.0_cm0/Core/Include
opts=(-mcpu=cortex-m0 -mthumb -Og -g -DSTM32F051x8 -DUSE_HAL_DRIVER -ICore/Inc -I"$h/Inc" -I"$d/Include" -I"$c" -ffunction-sections -fdata-sections)
for f in main stm32f0xx_hal_msp stm32f0xx_it sysmem; do
    "$cc" "${opts[@]}" -c "Core/Src/$f.c" -o "$tmp/$f.o"
done
arm-none-eabi-ar rcs "$tmp/cleared.a" "$tmp"/*.o

python3 tools/libmatch.py "$ref" "$tmp/cleared.a" --expect docs/FUNCTION_LICENSING.tsv > "$tmp/match.tsv"
# expected: every published Core/ function
awk -F'\t' 'NR>1 && $5 ~ /^Core\// && $9 == "yes" {split($3,a,","); print a[1]}' docs/FUNCTION_LICENSING.tsv | sort > "$tmp/expected"
awk -F'\t' '$8 == "EXACT" {split($4,a,","); print a[1]}' "$tmp/match.tsv" | sort > "$tmp/exact"
missing=$(comm -23 "$tmp/expected" "$tmp/exact")
n=$(wc -l < "$tmp/expected")
if [ -n "$missing" ]; then
    echo "FAIL: not byte-identical at the reference address:"; echo "$missing"
    grep -F -f <(echo "$missing") "$tmp/match.tsv" || true
    exit 1
fi
echo "PASS: all $n published application functions are byte-identical to the stock image (relocations masked, calls checked)."
