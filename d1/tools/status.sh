#!/usr/bin/env bash
# Regression check (Dimmer 1): build the image, score every application
# function at its original address and compare the whole image with the
# local reference.
# usage: tools/status.sh        needs reference/d1_stm.bin and analysis/targets.tsv (local, not in git)
# Prints three separate metrics: function-level identity, aligned image
# similarity (tools/imgsim.py) and absolute byte identity (differing bytes by
# position, with the function they fall in); also image size and SHA-256.
# Exit status 0 only for a byte-identical image.
set -euo pipefail
cd "$(dirname "$0")/.."
ref=reference/d1_stm.bin
./build.sh >/dev/null
. ./sources.sh
scores=$(tools/score.sh "${app[@]}" Core/Src/soft_timer.c)
scores=$(awk -F'\t' '$6!="NONE"' <<<"$scores")
echo "functions: $(awk -F'\t' '$6=="EXACT"' <<<"$scores" | wc -l) exact of $(wc -l <<<"$scores")"
awk -F'\t' '$6!="EXACT" {printf "  %-28s %5s bytes  %s\n", $2, $3, $5}' <<<"$scores"
bin=build/firmware.bin
echo "image: $(stat -c%s "$bin") bytes (original $(stat -c%s "$ref"))  sha256 $(sha256sum "$bin" | cut -c1-16)…"
nd=$(cmp -l "$bin" "$ref" 2>/dev/null | wc -l || true)
echo "differing bytes (absolute, by position): $nd"
python3 tools/imgsim.py "$bin" "$ref"
cmp -l "$bin" "$ref" 2>/dev/null | awk '{print strtonum($1)-1+0x08000000}' | python3 -c '
import sys
t=[(int(a,16),int(s),n) for a,s,n in (l.split()[:3] for l in open("analysis/targets.tsv") if l[0].isdigit())]
hits={}
for line in sys.stdin:
    a=int(line)
    for b,s,n in t:
        if b<=a<b+s: hits[n]=hits.get(n,0)+1; break
    else: hits["(outside functions)"]=hits.get("(outside functions)",0)+1
for n,c in hits.items(): print("  %-28s %3d bytes differ" % (n,c))
'
if cmp -s "$bin" "$ref"; then echo "BYTE-IDENTICAL"; else exit 1; fi
