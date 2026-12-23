#!/usr/bin/env bash
# Extract the startup objects (crt0.o, crtbegin.o, crtend.o, Cortex-M0+ multilib)
# from the Ubuntu 22.04 arm-none-eabi packages, for build.sh's CRT_DIR.
# usage: tools/fetch-crt.sh <outdir> [<dir with the .deb files>]
# Without a second argument the packages are downloaded from the Ubuntu archive.
# Both packages are verified against pinned SHA-256 sums before use.
set -euo pipefail
out=${1:?usage: fetch-crt.sh <outdir> [debdir]}
src=${2:-}
pool=https://archive.ubuntu.com/ubuntu/pool/universe
gcc_deb=gcc-arm-none-eabi_10.3-2021.07-4_amd64.deb
gcc_sha=236c000f69d94897c3ca9bea619152030b879156f1018be3753d2b9f1a27fd33
nl_deb=libnewlib-arm-none-eabi_3.3.0-1.3_all.deb
nl_sha=20a3900b6513496f476e959fe313ee339049fea0f298ac4d5daa0ea5c642fa58
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
get() { # name sha url
  if [ -n "$src" ]; then cp "$src/$1" "$work/$1"; else curl -sSfL -o "$work/$1" "$3"; fi
  echo "$2  $work/$1" | sha256sum -c --quiet -
}
get "$gcc_deb" "$gcc_sha" "$pool/g/gcc-arm-none-eabi/$gcc_deb"
get "$nl_deb" "$nl_sha" "$pool/n/newlib/$nl_deb"
mkdir -p "$out/thumb/v6-m/nofp"
for deb in "$gcc_deb" "$nl_deb"; do
  d="$work/${deb%%_*}"; mkdir -p "$d"
  (cd "$d" && ar x "$work/$deb" && tar xf data.tar.* --wildcards '*thumb/v6-m/nofp/crt*.o')
done
cp "$work/gcc-arm-none-eabi/usr/lib/gcc/arm-none-eabi/10.3.1/thumb/v6-m/nofp/crtbegin.o" \
   "$work/gcc-arm-none-eabi/usr/lib/gcc/arm-none-eabi/10.3.1/thumb/v6-m/nofp/crtend.o" \
   "$work/libnewlib-arm-none-eabi/usr/lib/arm-none-eabi/newlib/thumb/v6-m/nofp/crt0.o" \
   "$out/thumb/v6-m/nofp/"
sha256sum "$out"/thumb/v6-m/nofp/*.o
