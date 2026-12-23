#!/usr/bin/env bash
# Build using only the source tree, includes, linker script and compiler.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "$PWD/.tmp-clean.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp -R Core STM32F051X8_FLASH.ld vendor toolchain build.sh "$tmp/"
(cd "$tmp" && bash build.sh)
cmp build/firmware.bin "$tmp/build/firmware.bin"
echo "PASS. Independent BIN reproduced without analysis, reference or existing build outputs."
