# Toolchain provenance

## Identification result
The reference image `stm_from_SHDM-2_v1.14.0.bin` was built with
**GNU Arm Embedded Toolchain 10-2020-q4-major** (GCC 10.2.1 20201103, newlib 3.3.0 / newlib-nano,
binutils 2.35), multilib `thumb/v6-m/nofp` (Cortex-M0, soft-float).

Evidence (reproducible with `tools/libmatch.py`, relocated bytes masked, compared at the
original reference addresses):

| Library objects (v6-m/nofp) | 7-2018-q2 | 8-2019-q3 (V8) | 9-2020-q2 | 10-2020-q4 | 10.3-2021.10 | ST "GNU Tools for STM32 10.3-2021.10" |
|---|---|---|---|---|---|---|
| libgcc soft-float (addsf3 … truncdfsf2, 0x08000520–0x08002fe0) | no | no | 2 of 22 | **all 22** | 21 of 22 (muldf3 differs) | 21 of 22 (muldf3 differs) |
| libgcc `_arm_cmpdf2`, `_arm_cmpsf2` | no | no | no | **yes** | yes | yes |
| libm `sin`, `__ieee754_rem_pio2`, `__kernel_cos/sin`, `__kernel_rem_pio2`, `fabs`, `floor`, `scalbn` | – | no | – | **all** | all except `__kernel_rem_pio2` | – |
| libc_nano `malloc`, `_malloc_r`, `memcpy`, `memset`, `__libc_init_array`, locks, `_sbrk_r`, `__errno` | – | partly | – | **all** | – | – |
| HAL 1.7.3 compiled `-Og` (exact sections) | – | 50 | – | 70 | 69 | 69 |

GCC 10.2.1 additionally reproduces `DMA_CalcBaseAndBitshift`, which 10.3.1 does not.
HAL release check under GCC 10.2.1: 1.7.3 gives the most exact functions of 1.7.2–1.7.7.

## Source of the toolchain (`tools/get_toolchain.sh`)
- Download: `https://developer.arm.com/-/media/Files/downloads/gnu-rm/10-2020q4/gcc-arm-none-eabi-10-2020-q4-major-x86_64-linux.tar.bz2`
- SHA-256 of the tarball: `21134caa478bbf5352e239fbc6e2da3038f8d2207e089efc96c3b55f1edcd618`
- The toolchain is not stored in this repository.  `tools/get_toolchain.sh` downloads the tarball, checks its
  SHA-256, unpacks it into `toolchain/` and checks the files below.  The reconstruction was verified with an
  unmodified subset of that tarball (driver, cc1, as, ld, objcopy/objdump/nm/readelf/ar/size,
  v6-m/nofp multilib libraries and CRT objects, newlib headers, specs files). Per-file hashes: `docs/toolchain_files.sha256`.
- Licenses: `toolchain/share/doc/gcc-arm-none-eabi/license.txt` (GPLv3 with GCC Runtime Library Exception for
  libgcc; newlib BSD-style licenses; binutils GPLv3). Full sources are published by Arm for this release
  (`gcc-arm-none-eabi-10-2020-q4-major-src.tar.bz2` on the same download page).

## Build settings (V10)
- Compile (all C files): `-mcpu=cortex-m0 -mthumb -Og -g -DSTM32F051x8 -DUSE_HAL_DRIVER -ffunction-sections -fdata-sections`
- Additionally for `Core/Src/dimmer.c` only: `-ftrack-macro-expansion=0` (the one remaining build-flag assumption of the reconstruction).
- Link (STM32CubeIDE default form): `-T STM32F051X8_FLASH.ld --specs=nosys.specs --specs=nano.specs -Wl,--gc-sections -static -Wl,--start-group -lc -lm -Wl,--end-group`
- Earlier builds (V9) also used `-fno-strict-aliasing`, `-fno-builtin-memset`, `-fno-ipa-cp`, `-nostartfiles`
  with explicit CRT objects and `-lm -lc -lgcc -lnosys`; none of these is needed for V10.

## Assumptions still open
- Only the compiler release is identified, not the IDE or build system.  `-Og` and
  `-ffunction-sections -fdata-sections` are inferred from matching code, not from a build log.
- The object link order (docs/RECONSTRUCTION.md) does not correspond to a known IDE default.
