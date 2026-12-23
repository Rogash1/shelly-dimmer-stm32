#!/usr/bin/env bash
# Reproducible firmware build (GNU Arm Embedded 10-2020-q4). Uses no reference or previous build outputs.
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
export PATH="$PWD/toolchain/bin:$PATH"
cc=arm-none-eabi-gcc
test "$("$cc" -dumpfullversion)" = 10.2.1
build=$(mktemp -d "$PWD/.tmp-build.XXXXXXXX")
trap '[ -n "${KEEP_BUILD:-}" ] || rm -rf "$build"' EXIT
h=vendor/stm32f0xx-hal-driver-1.7.3
d=vendor/cmsis-device-f0-2.3.4
c=vendor/cmsis-core-5.4.0_cm0/Core/Include
arch=(-mcpu=cortex-m0 -mthumb)
opts=("${arch[@]}" -Og -g -DSTM32F051x8 -DUSE_HAL_DRIVER -ICore/Inc -I"$h/Inc" -I"$d/Include" -I"$c" -ffunction-sections -fdata-sections)
# Object order reproduces the original link order (see docs/RECONSTRUCTION.md).
sources=(
  "$h"/Src/stm32f0xx_hal_{cortex,dma,gpio,rcc_ex,rcc,tim_ex,tim,uart_ex,uart}.c
  "$h"/Src/stm32f0xx_hal.c
  "$h"/Src/stm32f0xx_hal_{adc,adc_ex}.c
  Core/Src/{main,dimmer,uart_protocol,adc_measurement,soft_timer,stm32f0xx_hal_msp,stm32f0xx_it}.c
  "$d"/Source/Templates/system_stm32f0xx.c
  Core/Src/sysmem.c
  "$d"/Source/Templates/gcc/startup_stm32f051x8.s
)
objects=()
for f in "${sources[@]}"; do
    obj="$build/$(basename "${f%.*}").o"
    extra=()
    case "$f" in
      */dimmer.c) extra=(-ftrack-macro-expansion=0);;
    esac
    "$cc" "${opts[@]}" "${extra[@]}" -c "$f" -o "$obj"
    objects+=("$obj")
done
"$cc" "${arch[@]}" -T STM32F051X8_FLASH.ld --specs=nosys.specs -Wl,-Map="$build/firmware.map" -Wl,--gc-sections -static --specs=nano.specs \
  "${objects[@]}" -Wl,--start-group -lc -lm -Wl,--end-group -o "$build/firmware.elf"
arm-none-eabi-objcopy -O binary "$build/firmware.elf" "$build/firmware.bin"
arm-none-eabi-nm -nS "$build/firmware.elf" > "$build/symbols.txt"
mkdir -p build
cp "$build"/{firmware.elf,firmware.map,firmware.bin,symbols.txt} build/
wc -c build/firmware.bin
sha256sum build/firmware.bin
