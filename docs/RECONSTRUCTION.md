# Reconstruction notes

This document explains how the C sources in `Core/` reproduce the stock
STM32 co-processor firmware of the Shelly Dimmer 2 (`stm_from_SHDM-2_v1.14.0.bin`,
38 528 bytes, SHA-256 `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5`)
byte for byte.  It also lists every remaining assumption and every place where the
sources differ from a project as STM32CubeMX/CubeIDE would generate it.

## 1. What is original and what is reconstructed

| Part | Files | Origin |
|---|---|---|
| Application | `Core/Src/{main,dimmer,uart_protocol,adc_measurement,soft_timer}.c`, `Core/Inc/*.h` | reconstructed C |
| MSP / interrupts / heap | `Core/Src/stm32f0xx_hal_msp.c`, `stm32f0xx_it.c`, `sysmem.c` | reconstructed, CubeMX structure |
| HAL | `vendor/stm32f0xx-hal-driver-1.7.3/Src/*.c` | ST STM32CubeF0 HAL 1.7.3, unmodified (BSD-3-Clause) |
| CMSIS | `vendor/cmsis-device-f0-2.3.4` (`system_stm32f0xx.c`, `startup_stm32f051x8.s`), `vendor/cmsis-core-5.4.0_cm0` | unmodified templates (Apache-2.0) |
| Runtime | libgcc soft-float, newlib-nano libc/libm | from the GNU Arm Embedded 10-2020-q4 toolchain |
| Linker script | `STM32F051X8_FLASH.ld` | conventional STM32CubeIDE layout |

The build contains no copy of the original program: no opcode arrays, no
`.incbin`/`.byte`, no inline assembly code, no binary patches.  The reference
binary is read only by the verification tools.  `tools/clean_test.sh` rebuilds
the image from `Core/`, `vendor/`, `toolchain/`, the linker script and `build.sh`
alone.

Function and variable names are not in the binary; they are chosen by meaning.
The hardware roles in the comments come from the code (peripheral setup,
arithmetic).  They have not been checked against a schematic or on hardware.

## 2. How the layout is reproduced without special placement

### 2.1 Functions
With `-Og -ffunction-sections`, GCC 10 emits each translation unit's functions
callee-first in definition order (a postorder over the call graph).  If no
function in a file calls a function defined later in the same file, emission
order equals definition order.  The functions in each `Core/Src` file are
defined in their original order, and every call to a later function crosses a
file boundary.  The linker places input sections in object order, so the
conventional `*(.text) *(.text*)` rule reproduces all addresses.

### 2.2 Object link order
`build.sh` passes the objects in the original order:

1. HAL: `cortex, dma, gpio, rcc_ex, rcc, tim_ex, tim, uart_ex, uart, hal, adc, adc_ex`
2. `main.c, dimmer.c, uart_protocol.c, adc_measurement.c, soft_timer.c, stm32f0xx_hal_msp.c, stm32f0xx_it.c`
3. `system_stm32f0xx.c, sysmem.c, startup_stm32f051x8.s`
4. libraries `-lc -lm` (newlib-nano members are pulled in on demand, which gives
   the original order `__errno, __libc_init_array, malloc, memcpy, memset, _malloc_r, ...`
   followed by the libm members)

This order is inferred from the image.  It does not match the alphabetical order
that STM32CubeIDE would use with the file names chosen here.  The original file
names, and therefore the original order rule, are unknown.

### 2.3 Variables (SRAM layout)
All application state is defined as ordinary C variables in the file that owns
it.  There are no address aliases.  Two compiler properties determine the
addresses:

* **Sorting by name.**  With `-fdata-sections` every variable gets its own
  section, and GCC 10 emits those sections (object blocks) sorted by section
  name.  The vendor HAL shows this too: `uwTickFreq` precedes `uwTickPrio` in RAM
  although the source defines them the other way round.  The CubeMX handles show
  the same pattern (`htim1, htim14, htim15, htim16, htim2, htim3`).  **The
  variable names in each object file are therefore chosen so that their
  alphabetical order equals the original address order.**  Renaming a variable
  can move it.  Each file says so in a comment.
* **Word-aligned aggregates.**  The ARM backend gives global structs and arrays
  at least 4-byte alignment.  All gaps in the original layout follow from this
  rule, for example the 2-byte holes after each 6-byte `SoftwareTimer`.

| Object | SRAM range | Variables (in address = name order) |
|---|---|---|
| `stm32f0xx_hal.o` | 0x00–0x07, 0x9c | `uwTickFreq`, `uwTickPrio`, `uwTick` |
| `main.o` .data | 0x08–0x13 | `ramp_step`, `zero_cross_read`, `zero_cross_threshold` |
| `adc_measurement.o` .data | 0x14 | `mains_voltage` |
| `system_stm32f0xx.o` | 0x18 | `SystemCoreClock` |
| libc | 0x1c–0x7f | `_impure_ptr`, `impure_data` |
| crtbegin | 0x80–0x9b | `completed.1`, `object.0` |
| `main.o` .bss | 0xa0–0x38f | `active_input` … `grid_timeout`, `hadc` … `huart1`, `uart_reset_requested` … `zero_cross_window` |
| `dimmer.o` | 0x390–0x553 | `calibration` … `zero_cross_fault_count` |
| `uart_protocol.o` | 0x554–0x771 | `poll_status` … `warmup_timer` |
| `adc_measurement.o` | 0x774–0xf8b | `adc_buffer` … `weights` |
| `sysmem.o`, libc | 0xf8c–0xf9f | `heap_end`, `__malloc_free_list`, `__malloc_sbrk_start`, `errno`, malloc lock |

## 3. Remaining assumptions

1. **`-ftrack-macro-expansion=0` for `dimmer.c`.**  `calibration_map()` loads four
   table values through the macro `LOADPTS`.  At `-Og`, GCC's TER pass folds the
   index computation `i + 2` into the load only when both have the same source
   location.  With the macro and this flag, all tokens get the location of the
   macro invocation, which gives the reference instruction order.  Without the
   flag, 4 bytes differ (168 of 172 bytes of the function match).  The flag
   changes no other instruction in the file.
   Alternatives tested, none of which is identical: no flag; `-save-temps`
   (compiling from preprocessed input, for that file or for all files); the
   expansion written out on one line; that line padded beyond 4096 columns (where
   libcpp stops tracking columns).  The flag is an assumption fitted to the
   binary; there is no original build log that documents it.
2. **Toolchain and libraries.**  GNU Arm Embedded 10-2020-q4-major (GCC 10.2.1),
   HAL 1.7.3, CMSIS Device 2.3.4 / Core 5.4.0 are identified by exact matches of
   library and HAL code (docs/TOOLCHAIN.md), not from documentation.
3. **`-Og -g -ffunction-sections -fdata-sections`** are inferred from the code.
   `-g` does not influence the image.  `-fno-strict-aliasing`, `-fno-builtin-memset`
   and `-fno-ipa-cp`, used in earlier versions, turned out to be unnecessary.
4. **Object link order** (section 2.2) is inferred.
5. **Variable names** are constrained by their sort order (section 2.3).

## 4. Source constructs required by the original code generation

Each of the following is plain C, but a simpler spelling generates different code:

| Location | Construct | Reason |
|---|---|---|
| `uart_protocol.c` `command_poll()` | packed reply struct with a 32-bit field at offset 6 | GCC copies the misaligned field halfword by halfword (bit-field path of `store_field`), as in the original |
| `uart_protocol.c` `command_settings()` | `*(volatile uint16_t *)&ramp_step = step` | a plain assignment adds a sign conversion (+8 bytes) |
| `uart_protocol.c` `uart_rx_byte()` | volatile store `pos = 0` before the first byte | original stores twice |
| `adc_measurement.c` `adc_initial_cal2()` | volatile store of the peak value before the RMS value | original stores twice |
| `dimmer.c` `stop_timing()` | `output_flag = 0` twice | original stores twice |
| `main.c` TIM15 callback | `(void)` reads of two volatiles | original performs the reads |
| `adc_measurement.c` `adc_select()` | `return status + 1` | original computes the result from the HAL status |
| `dimmer.c` `calibration_map()` | `LOADPTS` macro | see section 3, item 1 |

## 5. Differences from a CubeMX/CubeIDE-generated project

* The application is split into five modules instead of `main.c` plus user code
  sections.  The split follows the original layout (section 2.1).
* `MX_*_Init()` functions do not check HAL return values and do not call
  `Error_Handler()`.  The original does not either.  `Error_Handler()` is empty.
* `SystemClock_Config()` clears its init structures with `memset()` instead of
  `= {0}`.
* The `MX_*` functions and the HAL callbacks are global, not `static`.
* There is no `.ioc` file.  The peripheral configuration is reconstructed from code.
* The link order and the variable names follow the original layout (sections 2.2, 2.3).

## 6. Electrical safety

The protection behaviour of the original firmware is kept unchanged.  dimmer.c
and adc_measurement.c document it: request limit 980/1000, minimum
conduction window and end margin of 200 µs, outputs off when width or period
is 0, mains frequency supervision (protection bit 0), and over-current detection
in leading-edge mode (protection bit 4).  An identical image does not prove that
the firmware is electrically safe.  Do not flash any build onto mains-powered
hardware without separate validation and approval.
