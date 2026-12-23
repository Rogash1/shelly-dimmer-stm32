#!/usr/bin/env bash
# Download the pinned GNU Arm Embedded Toolchain 10-2020-q4-major (Linux x86_64),
# verify its SHA-256 and unpack it into toolchain/.  The byte-identical build
# needs exactly this release (GCC 10.2.1, newlib-nano 3.3).
#
# The toolchain is not stored in this repository: it is ~150 MB and licensed
# separately (GPLv3 with the GCC Runtime Library Exception, newlib licenses).
set -euo pipefail
cd "$(dirname "$0")/.."

url=https://developer.arm.com/-/media/Files/downloads/gnu-rm/10-2020q4/gcc-arm-none-eabi-10-2020-q4-major-x86_64-linux.tar.bz2
sha=21134caa478bbf5352e239fbc6e2da3038f8d2207e089efc96c3b55f1edcd618
archive=${TOOLCHAIN_ARCHIVE:-.cache/$(basename "$url")}

if [ -x toolchain/bin/arm-none-eabi-gcc ] &&
   [ "$(toolchain/bin/arm-none-eabi-gcc -dumpfullversion)" = 10.2.1 ]; then
    echo "toolchain/ already contains GCC 10.2.1"
    exit 0
fi

mkdir -p "$(dirname "$archive")"
if [ ! -f "$archive" ]; then
    echo "Downloading $url"
    curl -fL --retry 3 -o "$archive.part" "$url"
    mv "$archive.part" "$archive"
fi
echo "$sha  $archive" | sha256sum -c -

rm -rf toolchain.tmp
mkdir toolchain.tmp
tar -xjf "$archive" -C toolchain.tmp --strip-components=1
rm -rf toolchain
mv toolchain.tmp toolchain

# The files the reconstruction was verified with (see docs/TOOLCHAIN.md).
if [ -f docs/toolchain_files.sha256 ]; then
    (cd toolchain && sha256sum --quiet -c ../docs/toolchain_files.sha256)
fi
echo "OK: toolchain/ = GNU Arm Embedded 10-2020-q4-major ($(toolchain/bin/arm-none-eabi-gcc -dumpfullversion))"
