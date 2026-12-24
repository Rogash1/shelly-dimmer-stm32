#!/usr/bin/env bash
# Analysis: compare the call sequence (bl targets, in address order) of one function
# in the reference with the same function compiled from SRC.  usage: tools/calls.sh FUNC SRC
set -euo pipefail
cd "$(dirname "$0")/.."
fn=$1; src=$2; shift 2
export PATH="$PWD/toolchain/bin:$PATH"
. ./sources.sh
h=vendor/stm32g0xx-hal-driver-1.4.5; d=vendor/cmsis-device-g0-1.4.3; c=vendor/cmsis-core-5.6.0_cm0/Include
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -Os -DSTM32G051xx -DUSE_HAL_DRIVER ${VARIANT_DEFS:-} $(src_flags "$src") -ICore/Inc -I$h/Inc -I$d/Include -I$c \
  -ffunction-sections -fdata-sections "$@" -c "$src" -o "$t/o.o"
read -r ref size < <(awk -F'\t' -v f="$fn" '$3==f{print $1, $2}' analysis/targets.tsv)
arm-none-eabi-objdump -D -b binary -marm -Mforce-thumb --adjust-vma=0x08000000 --start-address=0x$ref \
  --stop-address=$(printf '0x%x' $((0x$ref + size))) reference/lpsu_eu.bin \
  | awk '$0 ~ /\tbl\t/ {sub(/.*\tbl\t0x/,""); print}' \
  | while read -r a; do n=$(awk -F'\t' -v a="$(printf '%08x' 0x$a)" '$1==a{print $3}' analysis/targets.tsv); echo "${n:-$a}"; done > "$t/r"
sec=.text.$fn
arm-none-eabi-objdump -h "$t/o.o" | awk '{print $2}' | grep -qx "$sec" || sec=.text.startup.$fn
arm-none-eabi-objdump -dr -j "$sec" "$t/o.o" | awk '/R_ARM_THM_CALL/{print $3}' > "$t/o"
diff -y -W 80 "$t/r" "$t/o" || true
