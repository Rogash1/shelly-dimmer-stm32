#!/usr/bin/env bash
# Analysis: compile one source file like build.sh and compare one function with the
# reference at its target address (relocations masked), then show an instruction diff.
# usage: [VARIANT=us] tools/fdiff.sh FUNC SRC [extra cc opts]   (FUNC as named in analysis/targets.tsv)
# KEEP_DIR=<dir> also saves the two listings (r.s reference, o.s build) there.
set -euo pipefail
cd "$(dirname "$0")/.."
fn=$1; src=$2; shift 2
export PATH="$PWD/toolchain/bin:$PATH"
. ./sources.sh
h=vendor/stm32g0xx-hal-driver-1.4.5; d=vendor/cmsis-device-g0-1.4.3; c=vendor/cmsis-core-5.6.0_cm0/Include
variant=${VARIANT:-eu}
targets=analysis/targets.tsv
if [ "$variant" = us ]; then VARIANT_DEFS="${VARIANT_DEFS:-} -DSTES_VARIANT_US"; targets=analysis/targets_us.tsv; fi
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -Os -DSTM32G051xx -DUSE_HAL_DRIVER ${VARIANT_DEFS:-} $(src_flags "$src") -ICore/Inc -I$h/Inc -I$d/Include -I$c \
  -ffunction-sections -fdata-sections "$@" -c "$src" -o "$t/o.o"
arm-none-eabi-ar rc "$t/a.a" "$t/o.o"
python3 ../tools/libmatch.py reference/lpsu_$variant.bin "$t/a.a" --expect $targets --only o.o \
  | awk -F'\t' -v f="$fn" '{n=split($4,a,","); for(i=1;i<=n;i++) if(a[i]==f) print $3"\t"$5" bytes\t"$7"\t"$8}'
ref=$(awk -F'\t' -v f="$fn" '$3==f{print $1}' $targets)
sec=.text.$fn
arm-none-eabi-objdump -h "$t/o.o" | awk '{print $2}' | grep -qx "$sec" || sec=.text.startup.$fn
size=$(arm-none-eabi-objdump -h "$t/o.o" | awk -v s="$sec" '$2==s{print strtonum("0x"$3)}')
[ -n "$size" ] || { echo "no section .text.$fn"; exit 1; }
arm-none-eabi-objdump -D -b binary -marm -Mforce-thumb --adjust-vma=0x08000000 --start-address=0x$ref \
  --stop-address=$(printf '0x%x' $((0x$ref + size))) reference/lpsu_$variant.bin \
  | tail -n +8 | cut -f2- | sed -E 's/;.*//; s/<[^>]*>//; s/[[:space:]]+$//' > "$t/r.s"
arm-none-eabi-objdump -d -j "$sec" "$t/o.o" | tail -n +7 | cut -f2- | sed -E 's/;.*//; s/<[^>]*>//; s/[[:space:]]+$//' > "$t/o.s"
[ -n "${KEEP_DIR:-}" ] && cp "$t/r.s" "$t/o.s" "$KEEP_DIR/"
[ -n "${QUIET:-}" ] || diff -y -W 120 "$t/r.s" "$t/o.s" | ${PAGER_CMD:-cat}
