#!/usr/bin/env bash
# Reproducible Gen3/Gen4 coprocessor firmware build (GNU Tools for STM32 10.3-2021.10).
# usage: build.sh [eu|us]     (default eu).  Uses no reference or previous build outputs.
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
variant=${1:-eu}
# Toolchain: GNU Tools for STM32 10.3-2021.10 (GCC 10.3.1).
# CRT_DIR=<dir> takes the startup objects (crt0.o, crtbegin.o, crtend.o) from
# <dir>/thumb/v6-m/nofp instead of the toolchain.  The original image carries a
# crtbegin with the transactional-memory clone hooks and a crt0 whose atexit
# reference is strong (it decides newlib's archive pull order); GNU Tools for
# STM32 ships neither.  tools/fetch-crt.sh extracts the matching objects from
# the Ubuntu 22.04 gcc-arm-none-eabi/libnewlib-arm-none-eabi packages
# (see docs/TOOLCHAIN.md).
export PATH="$PWD/toolchain/bin:$PATH"
crt=()
[ -n "${CRT_DIR:-}" ] && crt=(-B"$CRT_DIR/")
cc=arm-none-eabi-gcc
test "$("$cc" -dumpfullversion)" = 10.3.1
build=$(mktemp -d "$PWD/.tmp-build.XXXXXXXX")
trap '[ -n "${KEEP_BUILD:-}" ] || rm -rf "$build"' EXIT
h=vendor/stm32g0xx-hal-driver-1.4.5
d=vendor/cmsis-device-g0-1.4.3
c=vendor/cmsis-core-5.6.0_cm0/Include
arch=(-mcpu=cortex-m0plus -mthumb)
defs=(-DSTM32G051xx -DUSE_HAL_DRIVER)
[ "$variant" = us ] && defs+=(-DSTES_VARIANT_US)
opts=("${arch[@]}" -Os "${defs[@]}" -ICore/Inc -I"$h/Inc" -I"$d/Include" -I"$c" -ffunction-sections -fdata-sections)
# Object order reproduces the original link order (see docs/LAYOUT.md).
app_a=()
app_b=()
app_c=()
. ./sources.sh
sources=(
  "${app_a[@]}"
  Core/Src/stm32g0xx_it.c Core/Src/stm32g0xx_hal_msp.c
  "$h"/Src/stm32g0xx_hal_{adc,adc_ex,comp,crc,crc_ex,iwdg,tim,tim_ex}.c
  "$h"/Src/stm32g0xx_hal{,_rcc,_rcc_ex,_flash,_flash_ex,_gpio,_dma,_dma_ex,_pwr,_pwr_ex,_cortex,_exti,_uart,_uart_ex}.c
  "${app_b[@]}"
  Core/Src/system_stm32g0xx.c Core/Src/syscalls.c Core/Src/sysmem.c
  "${app_c[@]}"
  Core/Startup/startup_stm32g051xx.s
)
objects=()
for f in "${sources[@]}"; do
    [ -e "$f" ] || continue
    obj="$build/$(basename "${f%.*}").o"
    # shellcheck disable=SC2046
    "$cc" "${opts[@]}" $(src_flags "$f") -c "$f" -o "$obj"
    objects+=("$obj")
done
"$cc" "${arch[@]}" "${crt[@]}" -T STM32G051C8TX_FLASH.ld --specs=nosys.specs -Wl,-Map="$build/firmware.map" -Wl,--gc-sections -static --specs=nano.specs \
  -u _printf_float "${objects[@]}" -Wl,--start-group -lc -lm -Wl,--end-group -o "$build/firmware.elf"
mkdir -p build
arm-none-eabi-objcopy -O binary "$build/firmware.elf" "build/firmware_$variant.bin"
cp "$build/firmware.elf" "build/firmware_$variant.elf"
cp "$build/firmware.map" "build/firmware_$variant.map"
arm-none-eabi-nm -nS "$build/firmware.elf" > "build/symbols_$variant.txt"
sha256sum "build/firmware_$variant.bin"
