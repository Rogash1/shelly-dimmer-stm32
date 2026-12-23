# v1.14.0-reconstruction.1 (source release)

First release of the reconstruction on `main`.  It replaces the replacement
firmware v51.x (kept on branch `archive/replacement-firmware`, tag `v51.7`).

## Contents
* Complete C source reconstruction of the STM32F051 co-processor firmware of
  Shelly Dimmer 2 firmware 1.14.0 (`Core/`).  **Reverse-engineered:** written
  by hand from disassembly and decompiler output of the stock image, without
  access to Shelly's source code.
* Build system, conventional linker script, unmodified ST HAL 1.7.3 / CMSIS
  with their licences, verification tools and host unit tests.
* Documentation: reconstruction notes, stock protocol, toolchain
  identification, verification report, licensing audit.
* ESPHome component [Rogash1/esphome-shelly-dimmer](https://github.com/Rogash1/esphome-shelly-dimmer)
  **v1.0.0** as submodule.

## Not included
No firmware binary.  The build is byte-identical to Shelly's image (38 528
bytes, SHA-256 `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5`).
For the comparison, download the official image from Shelly:

```bash
mkdir -p reference
python3 esphome-shelly-dimmer/tools/extract_stock_firmware.py --download -o reference/stm_from_SHDM-2_v1.14.0.bin
```

The script downloads `http://firmware.shelly.cloud/gen1/SHDM-2.zip`, checks the
package SHA-256 `6d2974aa2a8fc41b9238fb7c4332e707b696c32f78d299c72de543b29077485e`
and the image SHA-256 above, and extracts `stm.bin`.  The Ghidra / REA analysis
projects are not published.

## Legal status
The stock firmware is copyrighted by Shelly / Allterco Robotics; no licence from
the rights holder is known.  22.0 % of the image (66 functions and their data)
is reconstructed Shelly-specific logic whose redistribution rights are
unresolved (docs/LICENSE_ANALYSIS.md).  The GPLv3 of this project covers only
this project's own contribution.

## Verification
* Fresh checkout → `tools/get_toolchain.sh`, `build.sh`, `cmp` and
  `tools/check.py --strict` against the official image: byte-identical.
* `tools/clean_test.sh`, `tests/host.py`, `tools/verify_cleared.sh`: pass.
* ESPHome component: stock-firmware operation validated in Home Assistant on
  one device.  Not validated on hardware: flashing an STM32 image, 60 Hz mains,
  interrupt timing and the protection functions under fault conditions.

## Safety
The device switches mains voltage.  Flash only after separate validation and
approval, and never while the device is connected to mains.
