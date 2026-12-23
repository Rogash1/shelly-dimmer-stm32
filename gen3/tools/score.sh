#!/usr/bin/env bash
# Analysis: score every function of one or more source files at their target addresses.
# usage: tools/score.sh SRC...      prints section, size, score, state per function
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/toolchain/bin:$PATH"
. ./sources.sh
h=vendor/stm32g0xx-hal-driver-1.4.5; d=vendor/cmsis-device-g0-1.4.3; c=vendor/cmsis-core-5.6.0_cm0/Include
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for src in "$@"; do
  arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -Os -DSTM32G051xx -DUSE_HAL_DRIVER ${VARIANT_DEFS:-} $(src_flags "$src") -ICore/Inc -I$h/Inc -I$d/Include -I$c \
    -ffunction-sections -fdata-sections -c "$src" -o "$t/$(basename "${src%.*}").o"
done
arm-none-eabi-ar rc "$t/a.a" "$t"/*.o
python3 ../tools/libmatch.py reference/lpsu_eu.bin "$t/a.a" --expect analysis/targets.tsv | awk -F'\t' '{print $2"\t"$4"\t"$5"\t"$6"\t"$7"\t"$8}'
