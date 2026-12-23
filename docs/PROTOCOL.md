# Host protocol of the stock STM32 firmware (SHDM-2 v1.14.0)

Derived from the reconstructed source of the stock firmware (not published,
see LICENSES.md).  The commands that the ESPHome component uses (version 0x01,
switch 0x02, poll 0x10, settings 0x20) were confirmed on one device with the
factory firmware on 2026-12-23; the other commands have not been checked on a
device.  The command numbers and payload layouts below are the ones this
firmware image implements.

## Link
USART1, 115200 baud, 8N1, no flow control (STM32 PA9 = TX, PA10 = RX).  The
ESP8266 is the master.  The STM32 sends only replies.

## Frame
```
offset  0     1    2    3    4 .. 3+len   4+len   5+len   6+len
        0x01  id   cmd  len  payload      sum_hi  sum_lo  0x04
```
* `sum` is the 16-bit sum of the bytes `id`, `cmd`, `len` and the payload, sent big
  endian.
* Payload fields are little endian.
* A reply echoes `id` and `cmd`.  An "ack" reply has a 1-byte payload `0x01`.
* Receiver: a frame must be complete within 200 ms of its start byte.  At most
  246 stored bytes are accepted.  Frames with a wrong checksum and unknown
  commands are dropped without a reply.  While a frame is being processed,
  further bytes are ignored.

## Commands

| cmd | name | request payload | reply payload |
|---|---|---|---|
| 0x01 | version | none | 2 bytes: `0x6f 0x03` |
| 0x02 | switch | `int16 level` (0..1000) | ack (sent before processing) |
| 0x03 | fade | `int16 target`, `uint32 duration_ms` | ack (sent first) |
| 0x04 | relative dimming | `uint16 direction` (1 up, 2 down), `uint16 lower_limit`, `uint16 amount` | `uint16 direction`, `int16 level` |
| 0x05 | switch raw | `int16 level` | ack (sent first) |
| 0x10 | poll | none | 16 bytes, see below |
| 0x20 | settings | `int16 level`, `uint16 mode`, `uint16 ramp_step`, `uint16 threshold_x10`, `uint16 warmup_level`, `uint16 warmup_ms` | ack, only if the level was applied directly |
| 0x21 | warmup | `uint16 warmup_level`, `uint16 warmup_ms` | ack |
| 0x30 | calibration part 1 | 50 × (`uint16 x`, `uint16 y`) = 200 bytes | ack |
| 0x31 | calibration part 2 | 50 × (`uint16 x`, `uint16 y`) = 200 bytes | ack |
| 0x35 | calibration clear | none | ack |
| 0x40 | measurement input | `uint8 mode` (0..5) | ack |

### Semantics
* **Level** is in 1/1000.  `dimmer_set()` caps it at 980 and converts it into a
  conduction window per half wave.  Windows shorter than 200 µs are suppressed,
  and at least 200 µs before the end of the half wave are kept free.
* **0x02 switch** applies the level through the calibration curve.  If a warmup
  is configured, the light was off (previous level 0) and the new level is
  1..100, the warmup level is applied for `warmup_ms` first.  Ignored while a
  warmup is running.  Clears the protection flags.
* **0x05 switch raw**: like 0x02, but without the calibration curve and without warmup.
* **0x03 fade**: fades in 20 ms steps.  Durations ≤ 100 ms switch directly.
  Ignored while a warmup is running.
* **0x04 relative dimming**: moves the level by `ramp_step` (0x20, default 5)
  every 50 ms until `level ∓ amount` is reached.  Bounded by `lower_limit` when
  going down (and at least 10) and by 1000 when going up.
* **0x20 settings**: `mode` 1 = leading edge, 2 = trailing edge.  Any other value
  is treated as trailing edge.  `ramp_step` is accepted only in 1..100.
  `threshold_x10` is accepted only in 50..150 and sets the zero-cross debounce to
  `threshold_x10 / 10` samples.  Warmup fields are always stored.  The level is
  applied like 0x02.
* **0x30/0x31 calibration**: the table maps brightness (`y`) to phase-cut value
  (`x`).  It is used only when its last point is non-zero.  0x31 also clears the
  protection flags and stops the frequency supervision timer.
* **0x40 measurement input**: selects the ADC input mode (see
  `adc_measurement.c`): 3 = mean voltage in mV, 4 = power estimate (normal
  operation).

### Poll reply (0x10), 16 bytes
| offset | type | meaning |
|---|---|---|
| 0 | uint16 | protection flags: bit 0 mains frequency fault, bit 4 over-current |
| 2 | int16 | current level (0..1000) |
| 4 | uint16 | input mode 3 result in mV |
| 6 | uint32 | smoothed power estimate (input mode 4) |
| 10 | uint16 | flags: bit 0 zero cross on PB2, bit 1 waveform shape detected, bit 4 leading edge active, bit 5 60 Hz mains, bit 15 start-up complete |
| 12 | uint32 | always 0 |

## Differences from other Shelly dimmer protocols
The command map above differs from the one used by other Shelly dimmer hosts
(Tasmota's driver, ESPHome's `shelly_dimmer` component and the open-source
replacement firmware), where, for example, 0x01 is "switch" and 0x11 is
"version".  The exact relationship is analysed in the ESPHome integration work.
A host that talks to this STM32 image must use the table above.
