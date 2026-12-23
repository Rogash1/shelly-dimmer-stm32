# Shelly Dimmer 2 – STM32 co-processor firmware reconstruction

> This repository started as a fork of
> [jamesturton/shelly-dimmer-stm32](https://github.com/jamesturton/shelly-dimmer-stm32),
> an independent open-source replacement firmware (GPLv3).  On `main` that
> firmware has been replaced by a C source reconstruction of the **stock**
> STM32 firmware of the Shelly Dimmer 2.  The replacement firmware and its full
> history remain available: branch `archive/replacement-firmware` and tag
> `v51.7` (and upstream).

C source reconstruction of the STM32F051 co-processor firmware that ships with
Shelly Dimmer 2 firmware 1.14.0 (`stm_from_SHDM-2_v1.14.0.bin`).  Building
these sources with the pinned toolchain reproduces the original image
**byte for byte**:

| | |
|---|---|
| Image | 38 528 bytes |
| SHA-256 | `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5` |
| Toolchain | GNU Arm Embedded 10-2020-q4-major (GCC 10.2.1), newlib-nano |
| Libraries | STM32CubeF0 HAL 1.7.3, CMSIS Device F0 2.3.4, CMSIS Core 5.4.0 |

## Origin and legal status

**The application code is reverse-engineered.**  Shelly's source code was
never available.  The files in `Core/` were written by hand from disassembly
and decompiler output (Ghidra, REA) of the stock image and refined, function by
function, until the build was identical to the original.  The libraries (ST
HAL, CMSIS, GCC runtime, newlib) are unmodified third-party code.

The stock firmware is copyrighted by Shelly / Allterco Robotics.  No licence
from the rights holder is known.  A licensing audit
([docs/SOURCE_PROVENANCE.md](docs/SOURCE_PROVENANCE.md),
[docs/LICENSE_ANALYSIS.md](docs/LICENSE_ANALYSIS.md),
[docs/FUNCTION_LICENSING.tsv](docs/FUNCTION_LICENSING.tsv)) classifies the
image: 72.8 % third-party library code, 5.1 % project code without
Shelly-specific logic, and 22.0 % (66 functions and their data) reconstructed
Shelly-specific application logic whose redistribution rights are
**unresolved**.  The repository owner decided to publish the complete
reconstruction nevertheless.  The GNU GPL version 3 of this project covers only
this project's own contribution; it cannot grant rights that belong to Shelly.

Not included: the original image, any firmware binary built from these sources
(they are identical to the original), and the Ghidra / REA analysis projects.

> **Safety.**  The device switches mains voltage.  An identical image does not
> prove that firmware is electrically or functionally safe.  Do not flash any
> build onto a device without separate validation and approval, and never while
> the device is connected to mains.

## Layout
```
Core/Inc, Core/Src     reconstructed application (CubeMX structure)
  main.c               peripheral init, HAL callbacks, main loop
  dimmer.c             phase-cut control, calibration, mains supervision, fades
  uart_protocol.c      host (ESP8266) protocol, warmup
  adc_measurement.c    ADC capture, calibration, power estimate, over-current
  soft_timer.c         millisecond software timers
  stm32f0xx_hal_msp.c, stm32f0xx_it.c, sysmem.c, stm32f0xx_hal_conf.h
STM32F051X8_FLASH.ld   conventional linker script
build.sh               build (object order = original link order)
vendor/                unmodified ST HAL / CMSIS (with their licence files)
tools/                 toolchain download, comparison and release tools
tests/                 host unit tests
docs/                  RECONSTRUCTION, PROTOCOL, TOOLCHAIN, VERIFICATION, licensing audit
esphome-shelly-dimmer/ ESPHome external component (git submodule)
reference/             official image for comparison (not in git, see below)
```

## Build and verify (Linux / WSL, bash, python3)
```bash
git clone --recurse-submodules https://github.com/Rogash1/shelly-dimmer-stm32.git
cd shelly-dimmer-stm32
bash tools/get_toolchain.sh         # download + verify GNU Arm 10-2020-q4 into toolchain/
bash build.sh                       # build/firmware.{bin,elf,map}

# comparison reference: downloaded from Shelly, SHA-256 checked, never committed
mkdir -p reference
python3 esphome-shelly-dimmer/tools/extract_stock_firmware.py --download -o reference/stm_from_SHDM-2_v1.14.0.bin
cmp build/firmware.bin reference/stm_from_SHDM-2_v1.14.0.bin
python3 tools/check.py --strict     # exit 0 only for a byte-identical image
bash tools/clean_test.sh            # rebuild in an empty directory from sources only
python3 tests/host.py               # host unit tests (native gcc)
bash tools/verify_cleared.sh reference/stm_from_SHDM-2_v1.14.0.bin   # per-function check
```
`build/`, `reference/` and `release/` are ignored by git.  Do not commit or
upload firmware images.

## Official reference image
| | |
|---|---|
| Package | `http://firmware.shelly.cloud/gen1/SHDM-2.zip` (build `20230913-114008/v1.14.0-gcb84623`) |
| Package SHA-256 | `6d2974aa2a8fc41b9238fb7c4332e707b696c32f78d299c72de543b29077485e` |
| Location | `dimmer-l51-1.0/fs.bin`, SPIFFS file `stm.bin` |
| Image SHA-256 | `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5` |

## ESPHome
The submodule [`esphome-shelly-dimmer`](esphome-shelly-dimmer/)
([Rogash1/esphome-shelly-dimmer](https://github.com/Rogash1/esphome-shelly-dimmer))
is the ESPHome external component.  It supports the stock STM32 firmware and
the replacement firmware v51.x, and it keeps the stock firmware by default.
Stock-firmware operation was validated in Home Assistant on one device;
flashing an STM32 image with the component has not been tested on hardware.

## Branches and tags
| Ref | Content |
|---|---|
| `main` | the reconstruction |
| `archive/replacement-firmware`, tag `v51.7` | the previous replacement firmware |
| future `device/<name>` branches | device-specific work |

## Documentation
* [docs/RECONSTRUCTION.md](docs/RECONSTRUCTION.md): how byte identity is reached,
  remaining assumptions, differences from a generated CubeMX project.
* [docs/PROTOCOL.md](docs/PROTOCOL.md): UART protocol of the stock firmware.
* [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md): toolchain identification and provenance.
* [docs/VERIFICATION.md](docs/VERIFICATION.md): verification report.
* [docs/SOURCE_PROVENANCE.md](docs/SOURCE_PROVENANCE.md),
  [docs/LICENSE_ANALYSIS.md](docs/LICENSE_ANALYSIS.md),
  [docs/FUNCTION_LICENSING.tsv](docs/FUNCTION_LICENSING.tsv): licensing audit.
* [docs/RELEASE_NOTES.md](docs/RELEASE_NOTES.md): release notes.

## Licenses
See [LICENSES.md](LICENSES.md).  Short version: this project's own
contribution is GPLv3 (see LICENSE, as in the original fork); `vendor/` keeps
its BSD-3-Clause / Apache-2.0 licences; `stm32f0xx_hal_conf.h` keeps ST's
BSD-3-Clause; the submodule keeps the ESPHome licence; the program reproduced
by `Core/` is Shelly / Allterco Robotics' work, and no licence from them is
known.
