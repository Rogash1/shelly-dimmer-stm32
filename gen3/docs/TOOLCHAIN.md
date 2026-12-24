# Gen3 build toolchain: what is known, and how it is reproduced

The original build tool chain is not documented anywhere. Everything below was
derived offline by comparing builds with the stock image.

## Compiler and libraries: GCC 10.3, Arm newlib-nano
- Application and HAL code match **GCC 10.3.1** exactly. The compiler is GNU
  Tools for STM32 10.3-2021.10, and the Arm GNU Toolchain 10.3-2021.10 and the
  Ubuntu 22.04 `gcc-arm-none-eabi 15:10.3-2021.07-4` give identical code:
  118 application functions exact.
- Arm GCC 11.3 is clearly worse (93 exact), and Arm GCC 11.2 does not compile
  config.c.
- newlib-nano is the Arm/ST 10.3-2021.10 build (120 functions exact; the
  `memset` is the 16-byte size-optimised one).
- Ubuntu's `libnewlib-arm-none-eabi 3.3.0` is built for speed: 12 functions
  exact, and the image overflows flash. Arm 11.3 and 12.2 newlib give 81 and
  77 exact.

## Startup objects: not from the same tool chain
These objects come from the C runtime startup files, not the compiler or
newlib proper.
- **crtbegin.o**: the image carries `deregister_tm_clones`/`register_tm_clones`
  (0x080000b8–0x150). GNU Tools for STM32 10.3 and Arm 10.3 do not have them;
  that includes all 33 multilib variants. xPack 10.3.1-2.1/2.2/2.3 lack them
  too. Arm 11.2/11.3/12.2 and Ubuntu 22.04 10.3 have them. The image matches
  the Ubuntu crtbegin instruction for instruction (the weak
  `__deregister_frame_info` call is linked as `b.n; nop`).
- **crt0.o**: the original newlib pulls `lock.o` right after `localeconv.o`
  (three 2-byte lock stubs in front of `malloc`). That happens only if
  something referenced `atexit` strongly before newlib's second archive sweep.
  The Ubuntu crt0 does (`U atexit`, `U __libc_fini_array`); the Arm/ST crt0
  references both weakly. With the Ubuntu crt0 the newlib region matches at
  the original addresses.
- The linker version makes no difference: binutils 2.36.1 (ST) and 2.38
  (Ubuntu) give the same image.

So the original was most likely built with a distribution-packaged GCC 10.3
(Debian/Ubuntu style crt files) together with Arm's newlib-nano. The exact
package could not be pinned down. The build reproduces the result instead:
- **GNU Tools for STM32 10.3-2021.10** for compiling and linking;
- `crt0.o`, `crtbegin.o` and `crtend.o` from the Ubuntu 22.04 packages
  (`build.sh` with `CRT_DIR`). `tools/fetch-crt.sh <dir>` downloads and
  extracts them:

| Package | SHA-256 |
|---|---|
| gcc-arm-none-eabi_10.3-2021.07-4_amd64.deb | `236c000f69d94897c3ca9bea619152030b879156f1018be3753d2b9f1a27fd33` |
| libnewlib-arm-none-eabi_3.3.0-1.3_all.deb | `20a3900b6513496f476e959fe313ee339049fea0f298ac4d5daa0ea5c642fa58` |

The extracted objects are `crt0.o` 963230427d3e…, `crtbegin.o` 4aa2bc3a2698…
and `crtend.o` 2dc1dd88538e…. They are GPL runtime-exception / newlib-licensed
startup code from public packages, used unmodified.

## Code generation details that decide the layout
- **Section anchors** are on (the GCC default for ARM at -O1 and above) and
  needed: `config_points` and `proto_reset` match only with them. With anchors,
  GCC 10 emits a unit's `.data`/`.bss` variables **sorted by name**. Without
  anchors they come out in reverse definition order. Variable names in
  `adc.c`, `main.c`, `phase.c` and `uart.c` are chosen so they sort in the
  original RAM order. `tools/ramlayout.py` verifies every RAM symbol against
  the original's literal pools.
- **Function order** inside a unit follows GCC's reverse post-order over the
  call graph. External definitions come out in definition order, and static
  functions before them. Making `config_defaults` external gives the original
  order of config.o.
  - Open: adc.o. The original has `adc_recalibrate` before `adc_conv_cplt`.
    Neither definition order, prototypes, linkage, IPA flags nor helper
    references change GCC 10's order.
- `-fno-inline` is needed for phase.c and uart.c (groups B and C), see
  `sources.sh`. `-fno-toplevel-reorder` is not used: it keeps main.c's MX_*
  functions out of line.
- String literals are emitted in first-use order, which fixes some source
  shapes. For example, `mode_apply` prints "is already set!" once at the end.
