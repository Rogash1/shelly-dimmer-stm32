#!/usr/bin/env bash
# Analysis: score every function of one or more source files at its address
# in the reference image (relocations masked).
# usage: tools/score.sh SRC...     needs reference/d1_stm.bin and analysis/targets.tsv (local)
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/../toolchain/bin:$PATH"
. ./sources.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for src in "$@"; do
  arm-none-eabi-gcc "${opts[@]}" $(src_flags "$src") -c "$src" -o "$t/$(basename "${src%.*}").o"
done
arm-none-eabi-ar rc "$t/a.a" "$t"/*.o
python3 ../tools/libmatch.py reference/d1_stm.bin "$t/a.a" --expect analysis/targets.tsv | awk -F'\t' '{print $2"\t"$4"\t"$5"\t"$6"\t"$7"\t"$8}'
