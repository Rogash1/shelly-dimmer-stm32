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
| application functions exact | 122 of 127 |
| image size | 62,224 bytes = original |
| RAM symbols at the original address | all mapped symbols |
| differing bytes | 1,607 (inside the functions below) |

Non-exact functions, all at their original size:
- `adc_conv_cplt`/`adc_recalibrate`: both exact, but in swapped order.
- `adc_init`: 44/48, only the callback literal moves with the swap.
- `adc_process`: block order (cause traced, see below).
- `dimmer_control_tick`: scheduling and register allocation.
- `dimmer_slow_tick`: block order of the gamma/interpolation part.
- `proto_rx`: scheduling and register allocation.

The US variant (Gen4 US) is built from the same tree, see docs/VARIANTS.md.

### adc_process: cause of the block order

Traced in the GCC 10.3 dumps (`-fdump-tree-all -fdump-rtl-all`) and the
`bb-reorder.c` source:

1. At `-Os`, bbro uses the "simple" algorithm.  It walks the blocks in their
   current order and offers each block's existing fallthrough edge first.
   It then emits the chains in the order of their head blocks.  The final
   layout is therefore fixed by the block order that RTL expansion inherits
   from GIMPLE.  Probabilities, `__builtin_expect` and most flags have no
   influence on it.
2. The original falls through from the zero-countdown test to the
   restart tail (`ble` to the zero-tracking body).  The body forms its own
   chain, which is emitted after the `index >= 20` block.  For that, the body
   must follow the tail in GIMPLE block order.
3. Writing the body after the tail (reached by `goto`) moves only its `c == 0`
   part.  The C front end puts a goto-predictor `PREDICT` before every `goto`,
   so the `if` arm becomes a separate forwarder block.  CFG cleanup merges
   that forwarder with its single successor (the first block of the body).
   `gimple_merge_blocks()` keeps the forwarder's position, which pulls the
   block back before the tail.  An early return that restarts DMA, with a
   repeated tail, fails the same way: tail-merge joins the copies, and the
   merged block is folded into a forwarder in front of the decrement.
4. Experiment kept on the local branch `exp/gen3-adc-zero-goto`:
   `adc_process` 131 to 158 of 284 matching bytes, image 1,607 to 1,558
   differing bytes, size unchanged.  It is not merged into this branch
   because the function is still not exact.
