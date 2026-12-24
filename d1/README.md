# Shelly Dimmer 1: STM32 firmware reconstruction

C reconstruction of the STM32 firmware of the first-generation Shelly Dimmer
(STM32F031x6, 32 KB flash, 4 KB RAM, image 24,308 bytes).  The Dimmer 1
firmware is an earlier version of the Dimmer 2 code base in `../Core`; many
functions are byte-identical with it, the rest were rewritten from the
disassembly until they compile to the original instructions.

Local branch `dimmer1`; not published.

## Build

    ./build.sh            # -> build/firmware.{elf,bin,map}, prints size and SHA-256

| Item | Value |
|---|---|
| Compiler | Arm GNU Embedded 10-2020-q4-major (GCC 10.2.1), `../toolchain` (same as Dimmer 2; `../tools/get_toolchain.sh`) |
| Flags | `-mcpu=cortex-m0 -mthumb -Og -g -ffunction-sections -fdata-sections`, link with nano/nosys specs and `--gc-sections` |
| HAL | `../vendor/stm32f0xx-hal-driver-1.7.3` (shared with Dimmer 2) |
| CMSIS device | `../vendor/cmsis-device-f0-2.3.3`: the original `SystemInit` is the RCC-reset version that ST removed in 2.3.4.  2.3.3 shipped together with HAL 1.7.3 in STM32CubeF0. |
| Linker script | `STM32F031X6_FLASH.ld` (the Dimmer 2 script with 32 KB flash / 4 KB RAM) |
| Object order | HAL (cortex, dma, gpio, rcc_ex, rcc, tim_ex, tim, uart_ex, uart, hal), main, uart_protocol, dimmer, msp, it, system, soft_timer, startup, newlib (`sources.sh`) |

## Verification (local only)

The stock image is not part of the repository.  With a local copy at
`reference/d1_stm.bin` (SHA-256 `b0cb3aae…9c42`) and the address map
`analysis/targets.tsv`:

    tools/status.sh       # per-function scores + whole-image comparison; exit 0 only if byte-identical
    tools/score.sh SRC…   # score the functions of single files at their original addresses
    tools/fdiff.sh FUNC SRC

## Status

| | |
|---|---|
| Functions (application, MSP, handlers, soft timer) | 63 of 64 exact |
| Library code (HAL -Og, libgcc, newlib) | linked unmodified, at the original addresses |
| Whole image | 24,308 bytes = original size, **9 differing bytes** |
| RAM layout | all symbols at the original addresses |

Open differences:

* `command_poll` (9 bytes): the instructions are identical, but the local
  frame has the reply struct at `sp+0` instead of `sp+8` (and the volatile
  copy of the pulse count at `sp+36` instead of `sp+4`).

  Cause (traced in the GCC 10.2 sources, `reload1.c` and `ira-costs.c`): the
  struct address is a pseudo register with an equivalence `sfp + const`.  IRA
  rematerializes it at every use (the original's repeated `add r2, sp, #8`
  and the direct `[sp, #12]` and `[sp, #16]` stores) only if its "equivalence
  gain" stays above zero.  The gain starts at the cost of the defining insn (4
  units times the block frequency).  `note_reg_elim_costly()` subtracts the
  cost of the eliminated address for every halfword store, because Thumb-1
  has no `strh` with an sp base.  At IRA time that address is `sp + offset`.
  Offset 0 is a bare register with cost 0, so the gain survives.  Any other
  offset costs one instruction, the gain drops to 0 and IRA keeps the address
  in a low register (`str r3, [r2, #4]` and so on).
  So in the original the struct was at `sp+0` while IRA ran, and the 4-byte
  slot at `sp+4` was created afterwards: by reload, for a value that received
  no hard register.  That slot pushed the struct to `sp+8`.  A `volatile` local
  (any spelling) gets its slot at expand time, before IRA, and so cannot give
  this layout.  The reconstruction keeps the struct at `sp+0` (`reserved[24]`,
  the volatile copy above it): the instructions match, and only the frame
  offsets differ.  No natural C form tested so far makes GCC 10.2 spill a
  single-use value without register pressure.  Tested: a non-volatile copy,
  a `register` copy, a `register volatile` copy, a copy declared after the
  struct, and `"m"` and `"rm"` asm operands (diagnostics only).

## Compiler-specific assumptions

* `-ftrack-macro-expansion=0` for `dimmer.c` with the `LOADPTS` macro in
  `calibration_map()`: the same assumption as in the Dimmer 2 build
  (`../docs/RECONSTRUCTION.md`, section 3).  It changes no other instruction.
* Source spellings that select the original code generation, e.g. a separately
  named `limit` variable in `check_frequency()`, `average > 17999 ? 10000 : 8333`
  in `dimmer_set()`, the volatile copy of the pulse period in `command_poll()`,
  and per-field volatile qualifiers of `MainsMeasurement` (`dimmer.h`).

## Device notes

* Timers: TIM1 CC (second half wave), TIM2 CH2 input capture on PA1,
  TIM3 (end of slot), TIM14 (1 ms software tick, lowest priority), TIM16/17
  (gate outputs).  Zero cross on PB2 (EXTI2_3).  USART1 on PA9/PA10.
* No ADC and no TIM15, unlike Dimmer 2.
* Protocol differences from Dimmer 2: version bytes `0x3a 0x02`, no input or
  calibration-clear commands, a 12-byte poll reply (error, level, pulse
  period, status).
