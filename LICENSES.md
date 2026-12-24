# Licenses and provenance

| Path | Origin | License |
|---|---|---|
| `tools/`, `build.sh`, `run.sh`, `STM32F051X8_FLASH.ld`, `docs/` | written for this project | GPLv3, see [LICENSE](LICENSE) |
| `tests/` | written for this project | GPLv3, see [LICENSE](LICENSE) |
| `Core/Src/stm32f0xx_it.c`, `Core/Src/stm32f0xx_hal_msp.c`, `Core/Src/sysmem.c` | written for this project, STM32CubeMX conventions; no Shelly-specific logic (docs/LICENSE_ANALYSIS.md, 3.2) | GPLv3, see [LICENSE](LICENSE) |
| `Core/Src/{main,dimmer,uart_protocol,adc_measurement,soft_timer}.c`, `Core/Inc/{main,dimmer,uart_protocol,adc_measurement,soft_timer}.h` | **reverse-engineered** reconstruction of Shelly's stock STM32 firmware 1.14.0, written by hand from disassembly / decompiler output so that it compiles to the identical image | this project's contribution: GPLv3.  The reproduced program: © Shelly / Allterco Robotics, **no licence known, rights unresolved** (see below) |
| `Core/Inc/stm32f0xx_hal_conf.h` | STMicroelectronics HAL 1.7.3 configuration template, configuration values changed | BSD-3-Clause (ST notice in the file) |
| `vendor/stm32f0xx-hal-driver-1.7.3/` | STMicroelectronics, STM32CubeF0 HAL 1.7.3, unmodified | BSD-3-Clause (`License.md` in the directory) |
| `vendor/cmsis-device-f0-2.3.4/` | STMicroelectronics, CMSIS Device F0 2.3.4, unmodified | package `License.md`: Apache-2.0; file headers: BSD-3-Clause (both kept, both permit redistribution) |
| `vendor/cmsis-device-f0-2.3.3/` | STMicroelectronics, CMSIS Device F0 2.3.3 (github.com/STMicroelectronics/cmsis_device_f0, tag v2.3.3, commit 585a3b869a35), unmodified; used by the Dimmer 1 build (`d1/`) | package `License.md`: Apache-2.0; file headers: BSD-3-Clause (both kept, both permit redistribution) |
| `d1/` | Dimmer 1 reconstruction: same split as above (`d1/Core/Src/{main,dimmer,uart_protocol}.c` and headers reverse-engineered; `stm32f0xx_it.c`, `stm32f0xx_hal_msp.c`, scripts and docs written for this project) | as the corresponding rows above |
| `vendor/cmsis-core-5.4.0_cm0/` | Arm, CMSIS Core 5.4.0, unmodified | Apache-2.0 (`LICENSE.txt` in the directory) |
| `esphome-shelly-dimmer/` (submodule) | derived from ESPHome 2026.12.2 | ESPHome license: C++ GPLv3, Python MIT |
| toolchain (not included) | Arm GNU Embedded 10-2020-q4-major | GPLv3 with GCC Runtime Library Exception; newlib BSD-style |

## History of this repository
This repository is a fork of
[jamesturton/shelly-dimmer-stm32](https://github.com/jamesturton/shelly-dimmer-stm32)
(GPLv3; authors in the git history, among them James Turton, Jason2866 and
Roland Praml).  That replacement firmware is kept unchanged on the branch
`archive/replacement-firmware` and at tag `v51.7`, with its GPLv3 licence and
the libopencm3 submodule (LGPLv3).  The ST reference manuals and datasheets
(PDF) that the original fork contained are not part of `main`:
STMicroelectronics copyrights them, and they are available from st.com.

## Reverse-engineered application code: rights unresolved
The application code in `Core/` was not written from Shelly's source code,
which was never available.  It was written by hand from disassembly and
decompiler output (Ghidra, REA) of the stock image and refined until the build
is byte-identical to it.  It therefore reproduces Shelly's program.  A file-
and function-level audit ([docs/SOURCE_PROVENANCE.md](docs/SOURCE_PROVENANCE.md),
[docs/LICENSE_ANALYSIS.md](docs/LICENSE_ANALYSIS.md),
[docs/FUNCTION_LICENSING.tsv](docs/FUNCTION_LICENSING.tsv)) found: 72.8 % of
the 38 528-byte image is third-party library code with redistribution
licences, 5.1 % is project code without Shelly-specific logic, and 22.0 % (66
functions and their data) is reconstructed Shelly-specific application logic
for which **no redistribution permission is established**.  The repository
owner decided on 2026-12-23 to publish the complete reconstruction
nevertheless.  The GPLv3 of this project cannot grant rights that belong to
Shelly / Allterco Robotics; LICENSE_ANALYSIS.md, section 6, states the
permission that would resolve this.

## Not included
* the original image and every firmware binary built from `Core/`
  (byte-identical to the original);
* the Ghidra project, REA snapshot, decompiler export and instruction tables
  (kept local; they contain the image or machine translations of it).

A search for licence terms of Shelly's firmware (2026-12-23) found none that
permit redistribution.
