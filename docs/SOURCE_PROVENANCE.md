# Source provenance of the Shelly Dimmer 2 STM32 firmware reconstruction (V10)

Audit date: 2026-12-23.  Subject: the private V10 source tree (tag
`v10-clean-byte-identical`, branch `private/reconstruction`), whose build is
byte-identical to `stm_from_SHDM-2_v1.14.0.bin` (38 528 bytes, SHA-256
`2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5`).

> **Publication status.**  After this audit, the repository owner decided on
> 2026-12-23 to publish the complete reconstruction, including the 66
> functions classified below as Shelly-specific or unresolved.  The audit
> findings are unchanged: no redistribution permission for that part is
> established.  The "Audit: publishable" column in section 5 records the audit
> result, not the publication decision.

The per-function result is in [FUNCTION_LICENSING.tsv](FUNCTION_LICENSING.tsv).
The legal reasoning is in [LICENSE_ANALYSIS.md](LICENSE_ANALYSIS.md).  This
document records the evidence and the result.

## 1. Evidence used

| Evidence | What it shows | Where |
|---|---|---|
| Per-function comparison (`tools/funcstate.sh`, `tools/libmatch.py`) | Each linked function compared at its reference address, relocations masked, call targets decoded: 226 functions EXACT; the 10 PART rows are overridden weak HAL defaults, the startup alias group and an unlinked libc_nano duplicate | `FUNCTION_COVERAGE.tsv` (private), summarised in FUNCTION_LICENSING.tsv |
| Library identification | libgcc, libm and libc_nano objects of GNU Arm Embedded 10-2020-q4 match the image unmodified; HAL 1.7.3 compiled with GCC 10.2.1 `-Og` matches | [TOOLCHAIN.md](TOOLCHAIN.md) |
| Link map | Bytes per object and section for the whole image (vector table, code, constants, init arrays, initialised data) | `build/firmware.map` of a private build |
| Build configuration | Which sources are compiled and linked, flags, link order | `build.sh`, `STM32F051X8_FLASH.ld` |
| Git history | Origin of each file: vendor imports unmodified; `Core/` written during V7–V10 with the decompiler export as reference | private V9/V10 history (`034b7d5` adds the Ghidra decompilation export), `docs/history/v9/FINAL_REPORT.md` (private) |
| Licence files of the exact versions | see section 4 | `vendor/*/License.md`, `LICENSE.txt`, file headers, `toolchain/share/doc/gcc-arm-none-eabi/license.txt` |
| Public verification | Every published `Core/` function compiles to the identical bytes of the official image | `tools/verify_cleared.sh` (PASS, 32 of 32) |

How `Core/` was written: Shelly's C source code was never available.  The
application code was written by hand in V7–V10, using Ghidra / REA
disassembly and decompiler output of the reference image as the guide, and
refined until every function compiled to the identical bytes.  It is
therefore a decompilation-guided reconstruction, not an independent
implementation of the functionality.

## 2. Categories

| Category | Meaning |
|---|---|
| ST HAL | Unmodified STM32CubeF0 HAL 1.7.3 code |
| CMSIS | Unmodified CMSIS Device F0 2.3.4 templates (startup, `SystemInit`); CMSIS Core 5.4.0 headers (inlined only) |
| GCC runtime | libgcc and CRT objects of GNU Arm Embedded 10-2020-q4 |
| Newlib | newlib-nano 3.3 libc_nano / libm of the same toolchain |
| Independently developed | Written for this project; STM32CubeMX-convention hardware configuration, template handlers and trivial helpers that contain no Shelly-specific state or logic |
| Reconstructed Shelly-specific | Reconstructed Shelly application logic (dimming, zero-cross handling, measurement, protection, host protocol, start-up sequence) and its data |
| Unresolved | Mixed or unclear provenance |

## 3. Statistics

Functions: the 226 EXACT functions of the image.  Code bytes: the `.text`
section (37 000 bytes); library code bytes come from the link map and include
CRT objects and the startup `Default_Handler`, which have no row of their own.
Image bytes add the vector table, constants, init/fini arrays and initialised
data (38 528 bytes in total, the whole image).

| Category | Functions | % | Code bytes | % of code | Image bytes (code + data) | % of image |
|---|---:|---:|---:|---:|---:|---:|
| ST HAL | 79 | 35.0 | 9380 | 25.4 | 9422 | 24.5 |
| CMSIS | 2 | 0.9 | 84 | 0.2 | 304 | 0.8 |
| GCC runtime | 28 | 12.4 | 12088 | 32.7 | 12416 | 32.2 |
| Newlib | 19 | 8.4 | 5342 | 14.4 | 5914 | 15.3 |
| Independently developed | 32 | 14.2 | 1980 | 5.4 | 1980 | 5.1 |
| Reconstructed Shelly-specific | 65 | 28.8 | 7962 | 21.5 | 8316 | 21.6 |
| Unresolved | 1 | 0.4 | 136 | 0.4 | 136 | 0.4 |
| alignment fill | 0 | 0.0 | 28 | 0.1 | 40 | 0.1 |
| **Total** | 226 | 100 | 37000 | 100 | 38528 | 100 |

Summary: **72.8 %** of the image is third-party library code with
redistribution licences, **5.1 %** is cleared project code, and **22.0 %**
(8 452 bytes; 66 functions plus their constants and initialised data) is
Shelly-specific or unresolved; no redistribution permission is established
for it (published by owner decision, see the note at the top).

Regenerate with `python3 tools/licensing_report.py` in the private tree.

## 4. Third-party components (versions and licences as shipped)

| Component | Version (evidence) | Licence found in the shipped files | In this repository |
|---|---|---|---|
| STM32CubeF0 HAL driver | 1.7.3 (`Release_Notes.html`; best match among 1.7.2–1.7.7, TOOLCHAIN.md) | `License.md`: BSD-3-Clause, © 2016 STMicroelectronics; 139 files carry the ST BSD-3-Clause header | `vendor/stm32f0xx-hal-driver-1.7.3/`, unmodified |
| CMSIS Device F0 | 2.3.4 | **Two statements:** package `License.md` is Apache-2.0, while 66 of 67 source files carry the ST BSD-3-Clause header (© 2016 STMicroelectronics).  Both permit redistribution; both notices are kept | `vendor/cmsis-device-f0-2.3.4/`, unmodified |
| CMSIS Core (Cortex-M0) | 5.4.0 | `LICENSE.txt` Apache-2.0; headers `SPDX-License-Identifier: Apache-2.0` (© Arm Limited) | `vendor/cmsis-core-5.4.0_cm0/`, unmodified |
| HAL configuration header | HAL 1.7.3 `stm32f0xx_hal_conf_template.h` | ST BSD-3-Clause header retained; changes: module selection, `TICK_INT_PRIORITY` | `Core/Inc/stm32f0xx_hal_conf.h` |
| libgcc, CRT objects | GCC 10.2.1 20201103 (GNU Arm Embedded 10-2020-q4-major) | GPL-3.0 with GCC Runtime Library Exception 3.1 (`license.txt` of the toolchain) | not included; downloaded and verified by `tools/get_toolchain.sh` |
| newlib-nano libc / libm | newlib 3.3.0 (same toolchain) | newlib licences (Red Hat, UC Berkeley, Sun Microsystems fdlibm and others) listed in the toolchain `license.txt` | not included (toolchain download) |

## 5. Files of the V10 tree

| File | Category | Audit: publishable | Reason |
|---|---|---|---|
| `vendor/**` | ST HAL / CMSIS | yes | unmodified, licences included |
| `Core/Inc/stm32f0xx_hal_conf.h` | ST HAL (template) | yes | ST BSD-3-Clause template, configuration values only |
| `Core/Src/stm32f0xx_it.c` | Independently developed | yes | CubeMX template handlers (14 functions) |
| `Core/Src/stm32f0xx_hal_msp.c` | Independently developed | yes | CubeMX MSP pattern (4 functions) |
| `Core/Src/sysmem.c` | Independently developed | yes | standard `_sbrk` pattern |
| `Core/Src/main.c` | mixed | **partly**: public version with 13 of 20 functions | cleared: `read_pb7`, `read_pb2`, `MX_GPIO_Init`, `MX_DMA_Init`, `MX_TIM1/2/3/14/16/15_Init`, `MX_USART1_UART_Init`, `SystemClock_Config`, `Error_Handler`.  Withheld: `main`, `HAL_GPIO_EXTI_Callback`, `HAL_TIM_OC_DelayElapsedCallback`, `HAL_UART_RxCpltCallback`, `HAL_ADC_ConvCpltCallback`, `delay_service` (Shelly-specific), `MX_ADC_Init` (unresolved), and the application state variables |
| `Core/Inc/main.h` | mixed | partly (handles and init prototypes) | application declarations withheld |
| `Core/Src/dimmer.c`, `Core/Inc/dimmer.h` | Reconstructed Shelly-specific | no | phase-cut control, calibration curve, mains supervision, fades |
| `Core/Src/uart_protocol.c`, `Core/Inc/uart_protocol.h` | Reconstructed Shelly-specific | no | host protocol implementation, warmup |
| `Core/Src/adc_measurement.c`, `Core/Inc/adc_measurement.h` | Reconstructed Shelly-specific | no | measurement, start-up calibration, over-current supervision |
| `Core/Src/soft_timer.c`, `Core/Inc/soft_timer.h` | Reconstructed Shelly-specific | no | small, but part of the reconstructed application design |
| `STM32F051X8_FLASH.ld`, `build.sh`, `run.sh`, `tools/*` | Independently developed | yes | written for this project |
| `tests/host.py`, `tests/host.c.in` | Independently developed, but test withheld code | no | they test and declare the layout of withheld functions |
| `docs/RECONSTRUCTION.md` | Independently developed | no | describes the internal structure of the withheld code in detail |
| `docs/history/**`, `results/**`, `FUNCTION_COVERAGE.tsv` | project records | no | working records of the reconstruction; superseded for publication by this audit |
| `analysis/**` (Ghidra project, REA snapshot, decompiler export, instruction tables) | restricted analysis artifacts | no | contain the image or machine translations of it |
| `reference/stm_from_SHDM-2_v1.14.0.bin` | Shelly firmware | no | proprietary |
| `build/`, `release/` (generated images) | identical to the Shelly firmware | no | byte-identical to the proprietary image |

## 6. Public verification

With the complete sources published, a fresh checkout reproduces the whole
image: `build.sh`, then `cmp` and `tools/check.py --strict` against the
official image downloaded from Shelly (see README.md and VERIFICATION.md).
`tools/verify_cleared.sh` additionally compares the 32 functions of the
"Independently developed" category one by one (PASS, 32 of 32).
