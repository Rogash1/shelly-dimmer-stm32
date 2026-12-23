# Shelly Dimmer 2 – STM32 co-processor firmware reconstruction

> This repository started as a fork of
> [jamesturton/shelly-dimmer-stm32](https://github.com/jamesturton/shelly-dimmer-stm32),
> an independent open-source replacement firmware (GPLv3).  On `main` that
> firmware has been replaced by a project that reconstructs the **stock**
> STM32 firmware of the Shelly Dimmer 2 as C source.  The replacement firmware
> and its full history remain available: branch `archive/replacement-firmware`
> and tag `v51.7` (and upstream).

## Status

A C source reconstruction of the STM32F051 firmware that ships with Shelly
Dimmer 2 firmware 1.14.0 exists and builds **byte for byte** into the original
image:

| | |
|---|---|
| Image | 38 528 bytes |
| SHA-256 | `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5` |
| Toolchain | GNU Arm Embedded 10-2020-q4-major (GCC 10.2.1), newlib-nano |
| Libraries | STM32CubeF0 HAL 1.7.3, CMSIS Device F0 2.3.4, CMSIS Core 5.4.0 |

**The reconstructed sources (`Core/`), the analysis artifacts and the original
image are not published here.**  The original firmware is copyrighted by Shelly
/ Allterco Robotics, and no licence that permits redistributing it, or a source
form that compiles to it, is known.  These files stay private until
redistribution rights are established.  This repository contains everything
that can be redistributed: the build system, the conventional linker script,
the unmodified ST/Arm libraries, the verification tools, the protocol
documentation and the ESPHome component.

> **Safety.**  The device switches mains voltage.  An identical image does not
> prove that firmware is electrically or functionally safe.  Do not flash any
> build onto a device without separate validation and approval, and never while
> the device is connected to mains.

## Layout
```
STM32F051X8_FLASH.ld   conventional STM32CubeIDE-style linker script
build.sh               build script (expects the sources in Core/, not included)
run.sh                 build + comparison + host tests
vendor/                unmodified ST HAL 1.7.3 / CMSIS (with their licence files)
tools/                 toolchain download, byte and per-function comparison tools
docs/                  PROTOCOL.md, TOOLCHAIN.md, VERIFICATION.md, RELEASE_NOTES.md
esphome-shelly-dimmer/ ESPHome external component (git submodule)
```

## Official reference image
The stock image is the `stm.bin` file of Shelly's official SHDM-2 firmware
package, as served by Shelly's firmware API:

| | |
|---|---|
| Package | `http://firmware.shelly.cloud/gen1/SHDM-2.zip` (build `20230913-114008/v1.14.0-gcb84623`) |
| Package SHA-256 | `6d2974aa2a8fc41b9238fb7c4332e707b696c32f78d299c72de543b29077485e` |
| Location | `dimmer-l51-1.0/fs.bin`, SPIFFS file `stm.bin` |
| Image SHA-256 | `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5` |

```bash
git clone --recurse-submodules https://github.com/Rogash1/shelly-dimmer-stm32.git
cd shelly-dimmer-stm32
python3 esphome-shelly-dimmer/tools/extract_stock_firmware.py --download -o stm32_stock_3.111.bin
```

The script downloads the package from Shelly, checks both hashes and extracts
the image.  Nothing from Shelly is redistributed by this repository.

## Tools
```bash
bash tools/get_toolchain.sh         # download + verify GNU Arm 10-2020-q4 into toolchain/
python3 tools/check.py --strict     # byte comparison of build/firmware.bin with reference/
bash tools/funcstate.sh             # per-function comparison against the reference
```
`build.sh`, `run.sh`, `tools/clean_test.sh` and `tools/make_release.sh` need the
reconstructed sources and therefore only work in the private tree.

## ESPHome
The submodule [`esphome-shelly-dimmer`](esphome-shelly-dimmer/)
([Rogash1/esphome-shelly-dimmer](https://github.com/Rogash1/esphome-shelly-dimmer))
is the ESPHome external component.  It supports the stock STM32 firmware and
the replacement firmware v51.x, and it keeps the stock firmware by default.
Stock-firmware operation was validated in Home Assistant on one device (see
the component's changelog).  See its README.

## Branches and tags
| Ref | Content |
|---|---|
| `main` | this project (redistributable part) |
| `archive/replacement-firmware`, tag `v51.7` | the previous replacement firmware |
| future `device/<name>` branches | device-specific work |

## Documentation
* [docs/PROTOCOL.md](docs/PROTOCOL.md): UART protocol of the stock firmware.
* [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md): toolchain identification and provenance.
* [docs/VERIFICATION.md](docs/VERIFICATION.md): verification report of the
  reconstruction (run on the private tree).
* [docs/RELEASE_NOTES.md](docs/RELEASE_NOTES.md): release notes.

## Licenses
See [LICENSES.md](LICENSES.md).  Short version: the files written for this
project are GPLv3 (see LICENSE, as in the original fork); `vendor/` keeps its
BSD-3-Clause / Apache-2.0 licences; the submodule keeps the ESPHome licence.
