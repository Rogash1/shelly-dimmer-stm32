# v1.14.0-reconstruction.1

First release of the reconstruction project on `main`.  It replaces the
replacement firmware v51.x (kept at tag `v51.7`).

## Contents
* Build system, conventional linker script and the unmodified ST HAL 1.7.3 /
  CMSIS libraries for the STM32F051 of the Shelly Dimmer 2.
* The cleared part of the reconstructed source (32 functions: CubeMX-style
  peripheral initialisation, interrupt handlers, MSP, `_sbrk`, HAL
  configuration), verified byte for byte against the official image by
  `tools/verify_cleared.sh`.
* Licensing audit: docs/SOURCE_PROVENANCE.md, docs/LICENSE_ANALYSIS.md,
  docs/FUNCTION_LICENSING.tsv.
* Verification tools: toolchain download with checksums, strict byte
  comparison, per-function comparison.
* Documentation of the stock UART protocol and of the toolchain identification.
* ESPHome component [Rogash1/esphome-shelly-dimmer](https://github.com/Rogash1/esphome-shelly-dimmer)
  **v1.0.0** as submodule.

## Not included
No firmware binary, and not the Shelly-specific part of the reconstructed
source (66 functions and their data, 22.0 % of the image), so the complete
firmware cannot be built from this release.  No redistribution permission is
established for that part (docs/LICENSE_ANALYSIS.md).  The reconstructed build
is byte-identical to Shelly's proprietary image (38 528 bytes, SHA-256
`2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5`), and no
redistribution licence is known.  Obtain the official image from Shelly instead:

```bash
python3 esphome-shelly-dimmer/tools/extract_stock_firmware.py --download -o stm32_stock_3.111.bin
```

The script downloads `http://firmware.shelly.cloud/gen1/SHDM-2.zip`, checks the
package SHA-256 `6d2974aa2a8fc41b9238fb7c4332e707b696c32f78d299c72de543b29077485e`
and the image SHA-256 above, and extracts `stm.bin`.

## Use with ESPHome
Devices that run the stock STM32 firmware need no flashing:

```yaml
external_components:
  - source: github://Rogash1/esphome-shelly-dimmer@v1.0.0
    components: [shelly_dimmer]

light:
  - platform: shelly_dimmer
    name: Light
    firmware: stock
```

To return a device from the replacement firmware v51.x to the stock firmware,
use the extracted image with `firmware: {type: stock, path: ..., update: true}`.
The component accepts only an image whose SHA-256 equals the stock image.

## Validation
* Byte identity of the reconstruction: verified offline (`cmp`,
  `tools/check.py --strict`, clean rebuild), see docs/VERIFICATION.md.
* ESPHome component: stock-firmware operation validated in Home Assistant on one
  device with the factory STM32 firmware.
* Not validated on hardware: flashing an STM32 image with the component, 60 Hz
  mains, interrupt timing and the protection functions under fault conditions.

## Safety
The device switches mains voltage.  Flash only after separate validation and
approval, and never while the device is connected to mains.
