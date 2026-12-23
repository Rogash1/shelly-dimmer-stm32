#!/usr/bin/env bash
# Analysis: classify every linked function of the current build by a
# relocation-masked comparison at its reference address.
# Output: results/funcstate.tsv (object section funcs size refaddr score state)
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/toolchain/bin:$PATH"
rm -rf .tmp-build.*
KEEP_BUILD=1 bash build.sh >/dev/null
B=$(ls -d .tmp-build.*)
arm-none-eabi-ar rc "$B/all.a" "$B"/*.o
lib=$(dirname "$(arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -print-libgcc-file-name)")
nofp="$PWD/toolchain/arm-none-eabi/lib/thumb/v6-m/nofp"
tmp=$(mktemp); trap 'rm -f "$tmp"; rm -rf "$B"' EXIT
python3 tools/libmatch.py reference/stm_from_SHDM-2_v1.14.0.bin "$B/all.a" "$lib/libgcc.a" "$nofp/libm.a" "$nofp/libc_nano.a" --expect results/functions.tsv > "$tmp"
# keep only functions that exist in the reference function list and are linked
arm-none-eabi-nm build/firmware.elf | awk '{print $3}' | sort -u > "$tmp.linked"
awk -F'\t' 'NR==FNR{if(FNR>1 && $3!="unresolved") r[$3]=1; next} FILENAME==ARGV[2]{l[$1]=1; next}
  {n=split($4,f,","); for(i=1;i<=n;i++) if((f[i] in r) && (f[i] in l)){print; break}}' \
  results/functions.tsv "$tmp.linked" "$tmp" | cut -f2- | sort -t$'\t' -k5 > results/funcstate.tsv
rm -f "$tmp.linked"
awk -F'\t' '{c[$7]++; b[$7]+=$4} END{for(k in c) printf "%s %d functions %d bytes\n", k, c[k], b[k]}' results/funcstate.tsv
