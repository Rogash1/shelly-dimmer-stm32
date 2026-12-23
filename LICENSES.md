# Licenses and provenance

| Path | Origin | License |
|---|---|---|
| `tools/`, `build.sh`, `run.sh`, `STM32F051X8_FLASH.ld`, `docs/` | written for this project | GPLv3, see [LICENSE](LICENSE) |
| `vendor/stm32f0xx-hal-driver-1.7.3/` | STMicroelectronics, STM32CubeF0 HAL 1.7.3, unmodified | BSD-3-Clause (`License.md` in the directory) |
| `vendor/cmsis-device-f0-2.3.4/` | STMicroelectronics, CMSIS Device F0 2.3.4, unmodified | Apache-2.0 (`License.md` in the directory) |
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

## Not included: reconstructed sources, analysis, original image
The stock STM32 firmware is copyrighted by Shelly / Allterco Robotics.  No
licence that permits redistributing it is known.  The following material
therefore stays private and is **not** part of this repository:

* `Core/`: the hand-written C reconstruction.  It contains no copied machine
  code, but it compiles to the identical image and so expresses the same
  program.
* `analysis/`: Ghidra project, REA snapshot, decompiler output and instruction
  tables, derived directly from the image.
* `reference/`: the original image.
* host tests and comparison results that contain or are derived from the above.

The official image can be downloaded from Shelly and verified with SHA-256, see
README.md.
