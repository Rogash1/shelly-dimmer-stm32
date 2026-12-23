#!/usr/bin/env bash
# Build, verify and package the firmware release (release/<name>/ and a .zip).
set -euo pipefail
cd "$(dirname "$0")/.."
name=shelly-dimmer2-stm32-v1.14.0-reconstructed
ref=2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5
bash build.sh >/dev/null
python3 tools/check.py --strict >/dev/null
test "$(sha256sum build/firmware.bin | cut -d' ' -f1)" = "$ref"
out=release/$name; rm -rf "$out"; mkdir -p "$out"
export PATH="$PWD/toolchain/bin:$PATH"
cp build/firmware.bin "$out/$name.bin"
cp build/firmware.elf "$out/$name.elf"
cp build/firmware.map "$out/$name.map"
arm-none-eabi-objcopy -O ihex build/firmware.elf "$out/$name.hex"
cp docs/RELEASE_NOTES.md "$out/RELEASE_NOTES.md"
git rev-parse HEAD > "$out/SOURCE_COMMIT"
(cd "$out" && sha256sum "$name".bin "$name".elf "$name".hex "$name".map > SHA256SUMS)
(cd release && rm -f "$name.zip" && python3 -c "import shutil;shutil.make_archive('$name','zip','.', '$name')")
cat "$out/SHA256SUMS"
