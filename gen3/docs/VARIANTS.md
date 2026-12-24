# STES power-stage variants (EU and US)

One source tree builds both STM32 images:

| Variant | Build | Reference image (local, not in git) | Used by |
|---|---|---|---|
| EU | `./build.sh eu` | `reference/lpsu_eu.bin`, sha256 `2ed20aab9f1316ed…` | Dimmer Gen3, Dimmer Gen4 (EU), Dimmer Gen4 ZB |
| US | `./build.sh us` (`-DSTES_VARIANT_US`) | `reference/lpsu_us.bin`, sha256 `7ec12520e3795b02…` | Dimmer Gen4 US |

Gen4 EU verification is therefore the EU result: the Gen4 EU firmware carries the
same STM32 image as Gen3 (see the acquisition records in Shelly_Multi_Gen).

## Differences

All differences are constants or small branches. Each was read from the
EU/US reference disassembly and confirmed when the function scored exact
against the US image. The constants are in `Core/Inc/app.h` (`STES_*`).
The branches are `#ifdef STES_VARIANT_US` in the source.

| Item | EU | US | Where |
|---|---|---|---|
| 0x30 version reply, byte 1 | 0 | 60 (0x3c) | `proto_rx` |
| NTC limit / offset | 490 / 489.686… | 796 / 795.145… | `adc_ntc_raw` |
| supply monitor scale | 223.0f | 103.0f | `adc_supply_peak` |
| power divisor | 235 | 160 | `adc_process` |
| current factor (/100) | 235 | 279 | `adc_process` |
| overtemperature trip / resume | 103 / 97 °C | 113 / 107 °C | `supervision_tick` |
| TIM2/TIM3 prescaler | 319 | 266 | `main` (MX_TIM2/3_Init, inlined) |
| minimum ramp | 1 ms | 12 ms | `dimmer_set_ramp` |
| zero-cross delay l-o / l-n | 40 / 110 | 34 / 136 | `phase_toggle_edge` |
| default mode (config flags) | 7 (trailing) | 1 (leading) | `config_defaults` |
| √2 in the 220 V grid test | 1.4142135f | 1.414214f | `dimmer_control_tick` case 2 |
| calibration flags (start and failure) | `flags |= 0x20003` | mode_ok = 1, trailing = 0, uncalibrated = 1 | `dimmer_calibrate`, case 11 |
| edge before calibration | toggle unless trailing | toggle if trailing | `dimmer_calibrate` |
| calibration case 1 | `phase_ready()` check, mode_b2 = 1 | no check, mode_b2 = 0 | `dimmer_control_tick` |
| calibration case 2 | next state 3 (l-o probe) | wiring = 0, next state 4 | `dimmer_control_tick` |

`phase_ready` has no caller in the US build and is not in the US image.

## Analysis files (local)

`analysis/` is not in git. To regenerate the US function map:

    arm-none-eabi-objdump -D -b binary -marm -Mforce-thumb \
        --adjust-vma=0x08000000 reference/lpsu_us.bin > analysis/ref_us.dis
    tools/usmap.py                 # writes analysis/targets_us.tsv
    tools/usmap.py show FUNC...    # prints a function of the US image

`tools/usmap.py` aligns the EU and US disassembly and moves every EU function
start (`analysis/targets.tsv`) to its US address.
`VARIANT=us` makes `tools/score.sh` and `tools/fdiff.sh` use the US image and map.
`tools/status.sh us` prints the whole-image result.
`tools/usdelta.py [eu|us]` shows where the build's function addresses drift
from the reference.

## Status (`tools/status.sh us`)

| | |
|---|---|
| application functions exact | 121 of 126 (`phase_ready` not linked) |
| image size | 62,208 bytes (original 62,216) |
| RAM symbols at the original address | all mapped symbols |

The 7 non-exact functions are the same as in EU (docs/LAYOUT.md). The image
is 8 bytes short because of `adc_process`. In the US original its code before
the literal pool ends 2 bytes off a word boundary, so an alignment `nop`
follows; in the build it does not. That comes from the open block-order
difference in this function. Every address after `adc_process` is shifted,
so most bytes of the image differ.
