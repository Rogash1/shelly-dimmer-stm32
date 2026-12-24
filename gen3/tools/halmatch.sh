#!/usr/bin/env bash
# Analysis: build HAL v1.4.5 with a given hal_conf.h and count exact function matches
# against the Gen3 reference image.  usage: halmatch.sh CONF.h [extra cflags...]
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
conf=$(realpath "$1"); shift
BIN=${ST_BIN:-$HOME/shelly_tc_cache/st/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.10.3-2021.10.linux64_1.0.0.202111181127/tools/bin}
h=$here/vendor/stm32g0xx-hal-driver-1.4.5
W=$(mktemp -d "${TMPDIR:-/tmp}/halm.XXXXXX")
mkdir -p "$W/inc" "$W/obj"; cp "$conf" "$W/inc/stm32g0xx_hal_conf.h"
for f in "$h"/Src/*.c; do
  b=$(basename "$f" .c); case $b in *template*|*ll_*) continue;; esac
  "$BIN/arm-none-eabi-gcc" -c -mcpu=cortex-m0plus -mthumb -Os -std=gnu11 -ffunction-sections -fdata-sections \
    -DSTM32G051xx -DUSE_HAL_DRIVER "$@" -I"$W/inc" -I"$h/Inc" -I"$here/vendor/cmsis-device-g0-1.4.3/Include" \
    -I"$here/vendor/cmsis-core-5.6.0_cm0/Include" "$f" -o "$W/obj/$b.o" 2>/dev/null || true
done
"$BIN/arm-none-eabi-ar" rcs "$W/hal.a" "$W"/obj/*.o
python3 "$here/../tools/libmatch.py" "$here/reference/lpsu_eu.bin" "$W/hal.a" > "$W/match.tsv" 2>/dev/null
echo "exact=$(awk -F'\t' '$8=="EXACT" && $5>=16' "$W/match.tsv" | wc -l) bytes=$(awk -F'\t' '$8=="EXACT" && $5>=16 {s+=$5} END{print s}' "$W/match.tsv") dir=$W"
