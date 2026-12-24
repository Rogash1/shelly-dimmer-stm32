# Gen3/Gen4 coprocessor (STES-EU `2ed20aab…`): image layout

Offline analysis of the stock image (62,224 bytes, base 0x08000000, STM32G051,
Cortex-M0+). Addresses are absolute. Nothing in this tree contains or is copied
from the image; the reference stays local (`gen3/reference/`, ignored by git).

## Toolchain and configuration (see Shelly_Multi_Gen/docs/GEN3_TOOLCHAIN.md)
- GNU Tools for STM32 10.3-2021.10, `-mcpu=cortex-m0plus -mthumb -Os`,
  `-ffunction-sections -fdata-sections`, newlib-nano with float printf.
- STM32CubeG0 HAL driver v1.4.5 with CMSIS device G0 v1.4.3 (same release date).
- `stm32g0xx_hal_conf.h` is the v1.4.5 template with
  `USE_HAL_{ADC,COMP,TIM,UART}_REGISTER_CALLBACKS = 1`. With this, every HAL
  function linked into the image matches exactly (106 functions ≥ 16 bytes,
  17,048 bytes). The template alone gives 83. Prefetch and tick priority stay at
  the template values: changing either loses matches.

## Section order
| Range | Content | Status |
|---|---|---|
| 0x08000000–0xb8 | vector table, 46 entries (16 + 30 IRQ) | |
| 0xb8–0x150 | crtbegin with TM clone hooks (`deregister_tm_clones`, `register_tm_clones`, `__do_global_dtors_aux`, `frame_dummy`) | exact with the Ubuntu crtbegin (docs/TOOLCHAIN.md) |
| 0x150–0x325c | plain `.text`: `strlen`, `__gnu_thumb1_case_*`, libgcc division and soft-float (`__aeabi_*`, `__clzsi2`) | exact |
| 0x325c–0x5534 | **application group A** (main at 0x368c) | reconstructed |
| 0x5534–0x55a8 | `stm32g0xx_it.c` (NMI, HardFault, SVC, PendSV, SysTick, IRQ handlers) | reconstructed |
| 0x55a8–~0x58f8 | `stm32g0xx_hal_msp.c` | reconstructed |
| ~0x58f8–0x9b88 | HAL in CubeMX Makefile order: adc, adc_ex, comp, crc, crc_ex, iwdg, tim, tim_ex, hal, rcc, rcc_ex, flash, flash_ex, gpio, dma, pwr_ex, cortex, uart, uart_ex | exact with the derived conf |
| 0x9b88–0xa334 | **application group B** (phase control: TIM compare registers, zero-cross filtering) | reconstructed |
| 0xa334 | `SystemInit` (empty: no `USER_VECT_TAB_ADDRESS`) | |
| 0xa336–0xa3a4 | `syscalls.c` (CubeIDE template) | |
| 0xa3a4–0xa3e4 | `sysmem.c` `_sbrk` (heap end 0x20004400 = 18 KiB − 1 KiB stack) | |
| 0xa3e4–0xa6bc | **application group C** (NTC temperature with `log()`, UART TX queue, …) | reconstructed |
| 0xa6bc–0xa71c | startup (`Reset_Handler`, `Default_Handler`) + `__errno` | |
| 0xa71c–~0xf0c0 | newlib-nano (printf incl. float, dtoa, malloc, stdio), libm `log`, then rodata | library exact |
| 0xf0c0–0xf310 | `.data` initialisers (copied to 0x20000000–0x20000250; `.bss` to 0x20001104). `FLASH_Program_Fast` sits here (RAM function) | |

## Reconstruction status (`tools/status.sh`)
Every module is reconstructed: groups A, B and C, it.c and msp.c, 127
application functions in all. The full link (`CRT_DIR=build-crt ./build.sh eu`,
see docs/TOOLCHAIN.md) gives an image of the original size (62,224 bytes).
Every function and RAM symbol sits at its original address, apart from the
adc.o swap below.

| | |
|---|---|
| application functions exact | 123 of 127 |
| image size | 62,224 bytes = original |
| RAM symbols at the original address | all mapped symbols |
| differing bytes | 1,302 (inside the functions below) |

Non-exact functions, all at their original size:
- `adc_conv_cplt`/`adc_recalibrate`: both exact, but in swapped order.
- `adc_init`: 44/48, only the callback literal moves with the swap.
- `dimmer_control_tick`: scheduling and register allocation.
- `dimmer_slow_tick`: block order of the gamma/interpolation part.
- `proto_rx`: 620/640. Only case 0x61/0x62 differs: the register assignment
  of the rx base, the channel and the level (see below).

The US variant (Gen4 US) is built from the same tree, see docs/VARIANTS.md.

### proto_rx: what the code told about the source

Each of these was read from the original instructions, then confirmed by
building the variant (score in brackets, of 640 scored bytes):

1. Reply tail (558). The original's checksum loop counts a register from the
   frame length (n + 5) down to 3. It seeds the sum with `frame - 5` and
   addresses the checksum slot as `frame - 1`. The payload length is a
   `uint16_t` that becomes the frame length (`n += 4`), and the new
   `*tx_len` is computed in an `int`. With an `int n`, GCC cannot reassociate
   the signed sum, and the loop keeps the plain `len` counter.
2. Read before write (597). `rx.buf[4]` is loaded before the stores to
   `out[]`. Those are `uint8_t` stores that may alias `rx`, so sched2 can only
   keep the load first if the source reads it first (cases 0x30, 0x41, 0x51,
   0x52). `restrict` on `tx` changes the switch head instead, so the original
   did not use it.
3. Index loop (613). `for (i = 0; i < len; i++) c = data[i];` becomes a new
   pointer IV in IVopts. It is set up after the length check, which matches
   the spill store after `bhi` and the `end, p` compare. A pointer loop
   coalesces `p` with `data`, so the store happens before the check.
4. Big-endian parameter (620). Case 0x64 is `u = rx.buf[4] << 8 | rx.buf[5]`.
   The `rev16`/`uxth` pair comes from GCC's bswap pass: it sees a
   byte-swapped 16-bit load, which a strict-alignment target splits into two
   `ldrb`. CMSIS `__REV16` (inline asm, 32-bit result) leaves the
   pre-`uxth` value live and changes the cross-jump with case 0x40.

Remaining, case 0x61/0x62. The original has the rx base in r5, the channel in
r6 and the level in r7; ours has r6, r7 and r5. In the IRA dump, the level
forms a copy thread with the shifted high byte (thread frequency 7000). That
equals the rx base pointer's frequency, and the tie goes to the lower allocno
number, so the level is coloured first. The following were tried and leave
the allocation unchanged:

- statement order;
- separate block-local variables, with any combination of types;
- using another existing variable for the channel or the level;
- every equivalent form of the `? 0 : 18` status code;
- a named `dimmer_measure` result in case 0x60;
- a combined `case 0x61: case 0x62:` with a test.

### adc_process: how the block order was matched

Traced in the GCC 10.3 dumps (`-fdump-tree-all -fdump-rtl-all`) and in the
`bb-reorder.c`, `tree-ssa-tail-merge.c` and C front-end sources:

1. At `-Os`, bbro uses the "simple" algorithm.  It walks the blocks in their
   current order and offers each block's existing fallthrough edge first.
   It then emits the chains in the order of their head blocks.  The final
   layout is therefore fixed by the block order that RTL expansion inherits
   from GIMPLE.  Probabilities, `__builtin_expect` and single `-f` options
   have no influence on it (all `-Os` options swept, on and off).
2. The original falls through from the zero-countdown test into the DMA
   restart and enters the zero-tracking body with `ble`.  So in GIMPLE the
   body follows the restart, and only one copy of the restart exists.  With
   two copies, RTL code hoisting loads `&adc_samples` early (not in the
   original).  Tree tail-merge cannot join copies that contain the
   `adc_handle` load (`vuse_escaped && vuse1 != vuse2`).
3. `goto body` does not work: the C front end puts a goto-predictor `PREDICT`
   before every `goto`.  The `if` arm becomes its own block, and CFG cleanup
   merges it with the body's first block, at the position of the `if` arm.
   `break` carries no `PREDICT` and jumps straight to the loop exit.  So the
   body follows a `do { ... break; ... restart; return; } while (0)` block
   and jumps back to `restart`.
4. Register allocation in the remaining blocks:
   - `uint8_t ok`: the flag no longer coalesces with `c`.
   - `i` declared before `sum`: the pseudo-register numbering gives the
     original copy direction for the shared zero.
   - `weighted = 0.0` before `count = 0`: the double zero then overlaps the
     integer zero in `r3`, so IRA picks `r0:r1` (Thumb-1 order r3, r2, r1,
     r0, and odd register pairs are penalised).  sched2 restores the
     original store order.

Experiments: local branches `exp/gen3-adc-zero-goto` (goto, 158 of 284) and
`exp/gen3-adc-break` (break, then the exact version).

Why the goto experiment gained 49 image bytes while the function score rose
by only 27: the score counts only the 284 unmasked bytes of the 332 code
bytes, and leaves out the literal pool.  The image count also includes:
- 5 bytes in masked relocation fields (`bl` and literal-pool references),
  which match once the instructions are at the original positions;
- 17 literal-pool bytes, whose order follows first use in the new block
  order.
Nothing outside the function changed (1,407 bytes either way).
