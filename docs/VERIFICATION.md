# Verification report (V10)

All checks run offline on the development machine (WSL2, Linux).  No device
access, no flashing, no hardware tests.

The comparison reference (`reference/`) is not part of the repository; a
fresh checkout downloads it from Shelly (README.md).  `tools/check.py`
runs its extended per-function report only when the local analysis artifacts
are present; without them it does the whole-image byte comparison, with the
same `--strict` semantics.

| Check | Command | Result |
|---|---|---|
| Build | `bash build.sh` | 38 528 bytes, SHA-256 `2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5` |
| Byte comparison | `cmp build/firmware.bin reference/stm_from_SHDM-2_v1.14.0.bin` | identical (exit 0) |
| Strict check | `python3 tools/check.py --strict` | exit 0; 38 528 of 38 528 bytes at the same offsets |
| Clean build | `bash tools/clean_test.sh` | PASS: identical image built from `Core/`, `vendor/`, `toolchain/` (from `tools/get_toolchain.sh`), linker script and `build.sh` only |
| Per-function comparison | `bash tools/funcstate.sh` | 226 sections EXACT (36 874 bytes).  The 10 PART rows are matcher artefacts: 8 weak 2-byte HAL defaults and the startup `Default_Handler` alias group, all overridden by strong definitions, plus the unlinked libc_nano copy of `scalbn`.  The image bytes at those addresses are identical. |
| Published functions (public tree) | `bash tools/verify_cleared.sh` (official image downloaded from Shelly) | PASS: 32 of 32 published `Core/` functions byte-identical at their reference addresses |
| Host unit tests | `python3 tests/host.py` (-O0 and -O2, `-Wall -Wextra -Werror`) | PASS: uart_rx_reset, uart_rx_byte, software_timer_ready, calibration_max, adc_max, adc_mean, adc_accumulate, dimmer_set, fade_clear, fade_update |
| Earlier baseline (V8) unchanged | `sha256sum -c SHA256SUMS.txt` in the V8 tree | all files OK |
| V9/V10 milestones preserved | tags `v9-byte-identical`, `v10-clean-byte-identical` and bundle backups (private project repository) | present |

## Method
* The cleanup was done in small steps.  After each step the full image was
  rebuilt and compared with `cmp` (see the git history of the `cleanup` branch).
* `tools/check.py` compares the whole image byte by byte.  Only `--strict` with
  exit code 0 counts as byte-identical.
* `tools/libmatch.py` / `tools/funcstate.sh` compare each linked section at its
  reference address.  Relocated fields are masked, and every `BL` target is
  decoded and checked separately.
* The reference image is only read for comparison.  It is never an input of the
  build.

## Limits
* The host tests cover selected hardware-independent functions only.
* Interrupt timing, phase-cut behaviour and the protection functions have not
  been tested on hardware.  Identical bytes give no electrical safety approval.
