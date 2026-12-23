# Licenses and provenance

| Path | Origin | License |
|---|---|---|
| `tools/`, `build.sh`, `run.sh`, `STM32F051X8_FLASH.ld`, `docs/` | written for this project | GPLv3, see [LICENSE](LICENSE) |
| `Core/Src/stm32f0xx_it.c`, `Core/Src/stm32f0xx_hal_msp.c`, `Core/Src/sysmem.c`, `Core/Src/main.c` and `Core/Inc/main.h` (public partial versions) | written for this project, STM32CubeMX conventions; cleared by the audit in docs/LICENSE_ANALYSIS.md | GPLv3, see [LICENSE](LICENSE) |
| `Core/Inc/stm32f0xx_hal_conf.h` | STMicroelectronics HAL 1.7.3 configuration template, configuration values changed | BSD-3-Clause (ST notice in the file) |
| `vendor/stm32f0xx-hal-driver-1.7.3/` | STMicroelectronics, STM32CubeF0 HAL 1.7.3, unmodified | BSD-3-Clause (`License.md` in the directory) |
| `vendor/cmsis-device-f0-2.3.4/` | STMicroelectronics, CMSIS Device F0 2.3.4, unmodified | package `License.md`: Apache-2.0; file headers: BSD-3-Clause (both kept, both permit redistribution) |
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

## Not included: Shelly-specific code, analysis artifacts, firmware images
A file- and function-level audit ([docs/SOURCE_PROVENANCE.md](docs/SOURCE_PROVENANCE.md),
[docs/LICENSE_ANALYSIS.md](docs/LICENSE_ANALYSIS.md),
[docs/FUNCTION_LICENSING.tsv](docs/FUNCTION_LICENSING.tsv)) separates the
reconstruction into third-party library code, cleared project code and
Shelly-specific code.  Of the 38 528-byte image, 72.8 % is library code with
redistribution licences and 5.1 % is cleared project code; 22.0 % (66
functions and their data) reproduces Shelly-specific application logic, for
which no redistribution permission is established.  Not included:

* `Core/Src/{dimmer,uart_protocol,adc_measurement,soft_timer}.c` and their
  headers, and the withheld functions and state of `Core/Src/main.c`
  (`main`, the HAL callbacks, `delay_service`, `MX_ADC_Init`);
* `analysis/` (Ghidra project, REA snapshot, decompiler output), which contains
  the image or machine translations of it;
* the original image and every generated firmware binary (byte-identical to
  the original);
* host tests and records that test or describe the withheld code.

The complete firmware therefore cannot be built from this repository.  The
cleared functions can be checked against the official image with
`tools/verify_cleared.sh`.  LICENSE_ANALYSIS.md, section 6, states the
permission that Shelly / Allterco Robotics would have to grant for the rest.

A search for licence terms of Shelly's firmware (2026-12-23) found none that
permit redistribution.
