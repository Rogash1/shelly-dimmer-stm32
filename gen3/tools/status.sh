#!/usr/bin/env bash
# Regression check: build the image, score every application function at its
# original address and compare the whole image with the local reference.
# usage: tools/status.sh [eu|us]   needs reference/lpsu_<variant>.bin (local, not in git);
#        us also needs analysis/targets_us.tsv (tools/usmap.py)
#        CRT_DIR defaults to build-crt (tools/fetch-crt.sh build-crt)
# Prints three separate metrics: function-level identity (exact functions),
# aligned image similarity (tools/imgsim.py, tolerant of address shifts) and
# absolute whole-image identity (position-by-position differing bytes); also
# image size, SHA-256 and RAM symbols at other addresses than in the original.
# Exit status 0 only for a byte-identical image.
set -euo pipefail
cd "$(dirname "$0")/.."
variant=${1:-eu}
ref=reference/lpsu_$variant.bin
export CRT_DIR=${CRT_DIR:-$PWD/build-crt}
[ -f "$CRT_DIR/thumb/v6-m/nofp/crtbegin.o" ] || { echo "missing CRT_DIR (tools/fetch-crt.sh build-crt)" >&2; exit 2; }
./build.sh "$variant" >/dev/null
. ./sources.sh
scores=$(VARIANT=$variant tools/score.sh "${app_a[@]}" "${app_b[@]}" "${app_c[@]}" Core/Src/stm32g0xx_it.c Core/Src/stm32g0xx_hal_msp.c)
# a function absent from this variant's reference map (not linked there) is not scored
tsv=analysis/targets.tsv; [ "$variant" = us ] && tsv=analysis/targets_us.tsv
scores=$(awk -F'\t' 'NR==FNR {have[$3]=1; next} $6!="NONE" || ($2 in have)' "$tsv" - <<<"$scores")
echo "functions: $(awk -F'\t' '$6=="EXACT"' <<<"$scores" | wc -l) exact of $(wc -l <<<"$scores")"
awk -F'\t' '$6!="EXACT" {printf "  %-28s %5s bytes  %s\n", $2, $3, $5}' <<<"$scores"
bin=build/firmware_$variant.bin
echo "image: $(stat -c%s "$bin") bytes (original $(stat -c%s "$ref"))  sha256 $(sha256sum "$bin" | cut -c1-16)…"
nd=$(cmp -l "$bin" "$ref" 2>/dev/null | wc -l || true)
echo "differing bytes (absolute, by position): $nd"
python3 tools/imgsim.py "$bin" "$ref"
moved=$(python3 tools/ramlayout.py "build/firmware_$variant.elf" "$ref" "$tsv" | grep -c MOVED || true)
echo "RAM symbols at other addresses: $moved"
if cmp -s "$bin" "$ref"; then echo "BYTE-IDENTICAL"; else exit 1; fi
