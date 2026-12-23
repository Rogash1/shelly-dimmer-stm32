#!/usr/bin/env bash
# Analysis: compile one source file like build.sh and compare one function with
# the reference at its known address (relocations masked).  Shows a side-by-side
# instruction diff.  usage: tools/fdiff.sh FUNC [SRC] [extra cc opts]
set -euo pipefail
cd "$(dirname "$0")/.."
fn=$1; src=${2:-Core/Src/main.c}; shift $(( $# >= 2 ? 2 : 1 )) || true
export PATH="$PWD/toolchain/bin:$PATH"
h=vendor/stm32f0xx-hal-driver-1.7.3; d=vendor/cmsis-device-f0-2.3.4; c=vendor/cmsis-core-5.4.0_cm0/Core/Include
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
extra=(); case "$src" in *dimmer.c) extra=(-ftrack-macro-expansion=0);; esac
arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -Og -g -DSTM32F051x8 -DUSE_HAL_DRIVER -ICore/Inc -I$h/Inc -I$d/Include -I$c \
  -ffunction-sections -fdata-sections "${extra[@]}" "$@" -c "$src" -o "$t/o.o"
arm-none-eabi-ar rc "$t/a.a" "$t/o.o"
python3 tools/libmatch.py reference/stm_from_SHDM-2_v1.14.0.bin "$t/a.a" --expect results/functions.tsv --only o.o \
  | awk -F'\t' -v f="$fn" '{n=split($4,a,","); for(i=1;i<=n;i++) if(a[i]==f) print $3"\t"$5" bytes\t"$7"\t"$8}'
ref=$(awk -F'\t' -v f="$fn" '$3==f{print $1}' results/functions.tsv)
size=$(arm-none-eabi-objdump -h "$t/o.o" | awk -v s=".text.$fn" '$2==s{print strtonum("0x"$3)}')
arm-none-eabi-objdump -d --start-address=0x$ref --stop-address=$(printf '0x%x' $((0x$ref + size))) analysis/rea/reference_analysis.elf \
  | tail -n +8 | cut -f2- | sed -E 's/;.*//; s/<[^>]*>//; s/[[:space:]]+$//' > "$t/r.s"
arm-none-eabi-objdump -d -j ".text.$fn" "$t/o.o" | tail -n +7 | cut -f2- | sed -E 's/;.*//; s/<[^>]*>//; s/[[:space:]]+$//' > "$t/o.s"
diff -y -W 110 "$t/r.s" "$t/o.s" | ${PAGER_CMD:-cat}
