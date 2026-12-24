#!/usr/bin/env bash
# Analysis: name reference functions in analysis/targets.tsv.  usage: tools/name.sh ADDR=NAME ...
cd "$(dirname "$0")/.."
for p in "$@"; do a=${p%%=*}; n=${p#*=}; a=$(printf '%08x' $((0x${a#0x} | 0x08000000)));
  awk -F'\t' -v OFS='\t' -v a="$a" -v n="$n" '$1==a{$3=n} {print}' analysis/targets.tsv > analysis/targets.tmp && mv analysis/targets.tmp analysis/targets.tsv; done
