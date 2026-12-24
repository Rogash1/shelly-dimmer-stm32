/*
 * dimmer.c - load calibration state machine (Gen3 LPSU, image 0x412c-0x4910)
 *
 * Reconstructed from the reference image; see analysis/LAYOUT.md for
 * provenance.  The calibration sequence detects the mains voltage class,
 * the load wiring (leading/trailing edge), the usable maximum level and a
 * 101-point power table, and derives the 11 interface calibration points.
 */
#include <string.h>
#include "main.h"
#include "app.h"

#define CAL_POINTS 101

typedef struct {
  uint8_t grid_220v;            /* 0x00 */
  uint8_t wiring;               /* 0x01: 1 = "l-o" */
  uint8_t mode_b2;              /* 0x02 */
  uint8_t pad3;
  int32_t max_level;            /* 0x04 */
  uint8_t mode_ok;              /* 0x08 */
  uint8_t state;                /* 0x09 */
  uint8_t request;              /* 0x0a */
  int32_t delay;                /* 0x0c */
  int32_t counter;              /* 0x10 */
  uint8_t uncalibrated;         /* 0x14 */
  bool level_fault;             /* 0x15 */
  bool sync_fault;              /* 0x16 */
  int32_t power;                /* 0x18 */
  int32_t index;                /* 0x1c */
  int32_t table[CAL_POINTS];    /* 0x20 */
  int32_t hw[CAL_POINTS];       /* 0x1b4 */
  int32_t avg_count;            /* 0x348 */
  int32_t avg_sum;              /* 0x34c */
} dimmer_cal_t;

static dimmer_cal_t dim;

static const calib_points_t default_points = {
  { 50, 220, 300, 360, 420, 470, 510, 570, 620, 690, 1000 }, 50, 1000
};

void dimmer_calibrate(int channel, uint32_t mode)
{
  config_header_t hdr;

  if (channel != 0)
    return;
  if (mode > 2)
    mode = 1;
  dim.request = mode;
  dimmer_set_ramp(0, 10);
  dimmer_set_level(0, 0);
  hdr = config_get();
#ifdef STES_VARIANT_US
  hdr.word1.raw = (uint16_t)hdr.word1.raw | (600 << 16);
  hdr.flags.mode_ok = 1;
  hdr.flags.trailing = 0;       /* US power stage starts in leading edge */
  hdr.flags.uncalibrated = 1;
#else
  hdr.flags.raw |= 0x20003;
  hdr.word1.raw = (uint16_t)hdr.word1.raw | (600 << 16);
#endif
  config_set(hdr);
#ifdef STES_VARIANT_US
  if (phase_edge_trailing())
#else
  if (!phase_edge_trailing())
#endif
    phase_toggle_edge();
  dim.delay = 1000;
  if (dim.request == 0) {
    calibration_init(0, 600, 0);
    debug_print("Ch%d Calibr. clear\r\n", 0);
    dim.state = 0;
    dim.uncalibrated = 1;
  } else {
    calibration_init(0, 1000, 0);
    debug_print("Ch%d Calibr. start\r\n", 0);
    dim.uncalibrated = 0;
    dim.state = 1;
  }
}

uint8_t dimmer_needs_calibration(int channel)
{
  if (channel != 0)
    return 1;
  return dim.uncalibrated;
}

bool dimmer_mode_flag(int channel)
{
  if (channel != 0)
    return false;
  return dim.state != 0;
}

void dimmer_control_tick(void)
{
  config_header_t hdr;
  calib_points_t *cp;
  int32_t *pt;
  int32_t lvl, v, i;
  float avg, scale;
  int32_t k;

  if (dim.delay) {
    dim.delay--;
    return;
  }

  switch (dim.state) {
  case 1:
    phase_set_mode(2);
    pc15_pulse_start();
    phase_overload_clear();
    adc_reset(0);
    dim.level_fault = 0;
    dim.sync_fault = 0;
    dim.delay = 3000;
    dim.state = 2;
#ifndef STES_VARIANT_US
    if (!phase_ready()) {
      dim.level_fault = 1;
      dim.state = 11;
    }
#endif
    dim.max_level = 1000;
#ifdef STES_VARIANT_US
    dim.mode_b2 = 0;
#else
    dim.mode_b2 = 1;
#endif
    dim.mode_ok = 1;
    dim.uncalibrated = 0;
    dim.grid_220v = 0;
    dim.wiring = 0;
    dim.power = 0;
    memset(dim.table, 0, sizeof(dim.table));
    dim.counter = 0;
    dim.avg_count = 0;
    dim.avg_sum = 0;
    break;

  case 2:
    dim.delay = 10;
    if (zero_cross_present()) {
      if (adc_supply_peak() / STES_SQRT2 > 170.0f)
        dim.grid_220v = 1;
      debug_print("Grid 220V %s\r\n", dim.grid_220v ? "true" : "false");
      dimmer_set_ramp(0, 200);
      dimmer_set_level(0, 1000);
#ifdef STES_VARIANT_US
      dim.wiring = 0;           /* no l-o wiring probe on the US stage */
      dim.state = 4;
#else
      dim.state = 3;
#endif
    } else if (++dim.counter > 400) {
      debug_print("No synchronization! ");
      dim.sync_fault = 1;
      dim.state = 11;
    }
    break;

  case 3:
    dim.delay = 10;
    lvl = dimmer_probe_level(0);
    if (phase_overload()) {
      v = lvl - 50;
      dim.max_level = v - v % 10;
      debug_print("Ch%d UV on lvl %d, max lvl %d ", 0, lvl, dim.max_level);
      if (dim.max_level < 250) {
        debug_print("Not enough Level! ");
        dim.level_fault = 1;
        dim.state = 11;
      } else {
        debug_print("\r\n");
        dim.wiring = 1;
        dim.mode_ok = 1;
        dim.state = 4;
      }
    } else if (!dimmer_busy(0)) {
      dim.state = 4;
      if (adc_power(0) <= 17) {
        debug_print("Ch%d Not enough Level! ", 0);
        dim.level_fault = 1;
        dim.state = 11;
      }
    }
    break;

  case 4:
    phase_overload_clear();
    dimmer_set_ramp(0, 10);
    if (dim.request == 2)
      dimmer_set_level(0, 0);
    else
      dimmer_set_level(0, 333);
    debug_print("Ch%d Toggle ", 0);
    if (dim.wiring != phase_edge_trailing()) {
      phase_toggle_edge();
      dim.delay = 2000;
    } else {
      debug_print("no need! ");
      dim.delay = 100;
    }
    dim.counter = 0;
    dim.state = 5;
    break;

  case 5:
    dim.delay = 100;
    phase_overload_clear();
    if (zero_cross_present()) {
      debug_print("Ch%d SYNC OK ", 0);
      if (dim.request == 2) {
        dimmer_set_level(0, 0);
        memcpy(config_points(0), &default_points, sizeof(default_points));
        dim.state = 10;
      } else {
        dim.state = 6;
      }
    } else {
      if (++dim.counter > 40) {
        debug_print("Ch%d No synchronization! ", 0);
        dim.sync_fault = 1;
        dim.state = 11;
      }
      debug_print("*");
    }
    break;

  case 6:
    dim.delay = 2000;
    phase_overload_clear();
    dimmer_set_level(0, dim.max_level);
    dim.state = 7;
    break;

  case 7:
    dim.delay = 10;
    v = adc_power(0);
    dim.power = v;
    debug_print("Ch%d Power max %d.%d\r\n", 0, v / 10, v % 10);
    lvl = 18;
    if (dim.wiring)
      lvl = 27;
    if (dim.power < lvl) {
      dim.level_fault = 1;
      dim.state = 11;
    } else {
      dim.index = 100;
      dim.state = 8;
      phase_overload_clear();
    }
    break;

  case 8:
    dim.delay = 400;
    if (dim.index >= 0) {
      if (dim.avg_count++ == 0)
        break;
      dim.avg_sum += adc_power(0);
      if (dim.avg_count <= 2)
        break;
      if (dim.index > 100)
        dim.index = 100;
      dim.table[dim.index] = dim.avg_sum / 2;
      dim.avg_sum = 0;
      dim.avg_count = 0;
      if (phase_overload()) {
        dim.max_level -= 20;
        debug_print("Ch%d Calib table restart\r\n", 0);
        dim.state = 6;
      }
      dimmer_set_level(0, dim.index * dim.max_level / 100);
      dim.index--;
    } else {
      dim.table[0] = 0;
      dim.table[1] = 0;
      pt = dim.table;
      for (i = 0; i < CAL_POINTS; pt++) {
        debug_print(",%d", *pt);
        if (++i == CAL_POINTS)
          break;
        if (i == 50)
          debug_print("\r\n");
      }
      debug_print("\r\n");
      dimmer_set_level(0, 0);
      dim.state = 9;
    }
    break;

  case 9:
    dim.delay = 10;
    if (dim.wiring) {
      dim.power -= 10;
      if (dim.power < 0)
        dim.power = 0;
      for (i = 0; i < CAL_POINTS; i++) {
        dim.table[i] -= 10;
        if (dim.table[i] < 0)
          dim.table[i] = 0;
      }
    }
    if (dimmer_busy(0))
      break;
    if (!uart_tx_idle())
      break;
    avg = (dim.table[98] + dim.table[99] + dim.table[100] + dim.power) / 4;
    if (!(avg < 1.0f)) {
      scale = 100.0f / avg;
      for (i = 0; i < CAL_POINTS; i++)
        dim.hw[i] = (int32_t)(dim.table[i] * scale + 0.0f + 0.5f);
    }
    debug_print("Ch%d Interface to hw:\r\n", 0);
    for (i = 0; i < CAL_POINTS; ) {
      debug_print(",%d", dim.hw[i]);
      if (++i == CAL_POINTS)
        break;
      if (i == 50)
        debug_print("\r\n");
    }
    debug_print("\r\n");
    cp = config_points(0);
    pt = cp->pt;
    for (k = 12; k < 100; k++)
      if (dim.hw[k] > 9)
        break;
    pt[0] = (k - 12) * 8;
    pt[1] = k * 10;
#define NEXT_POINT(n, lim)                    \
    for (k++; k < 100; k++)                      \
      if (dim.hw[k] > (lim))                     \
        break;                                   \
    pt[n] = k * 10;
    NEXT_POINT(2, 19)
    NEXT_POINT(3, 29)
    NEXT_POINT(4, 39)
    NEXT_POINT(5, 49)
    NEXT_POINT(6, 59)
    NEXT_POINT(7, 69)
    NEXT_POINT(8, 79)
    NEXT_POINT(9, 89)
#undef NEXT_POINT
    for (i = k + 1; i < 100; i++)
      if (dim.hw[i] > 97)
        break;
    i *= 10;
    if (i >= 900)
      pt[10] = i;
    else
      cp->pt[10] = 900;
    debug_print("Ch%d Cal.Points: %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d\r\n",
                0, pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], pt[6], pt[7], pt[8],
                pt[9], pt[10]);
    dim.state = 10;
    break;

  case 10:
    if (dimmer_busy(0)) {
      dim.delay = 10;
      break;
    }
    debug_print("Ch%d Calib DONE: wir %s, max %d\r\n", 0,
                dim.wiring ? "l-o" : "l-n", dim.max_level);
    hdr = config_get();
    dim.uncalibrated = 0;
    hdr.flags.raw = ((dim.wiring << 1 | dim.mode_ok | dim.mode_b2 << 2 |
                      dim.grid_220v << 18) & 0x60007) |
                    (hdr.flags.raw & 0xfff9fff8);
    v = dim.max_level;
    hdr.word1.raw = (uint16_t)hdr.word1.raw | (v << 16);
    config_set(hdr);
    dim.delay = 4000;
    dim.state = 0;
    calibration_init(0, v, 1);
    dimmer_set_ramp(0, 30);
    break;

  case 11:
    dimmer_set_level(0, 0);
    debug_print("Ch%d Calib fail!\r\n", 0);
    hdr = config_get();
    dim.uncalibrated = 1;
#ifdef STES_VARIANT_US
    hdr.word1.raw = (uint16_t)hdr.word1.raw | (600 << 16);
    hdr.flags.mode_ok = 1;
    hdr.flags.trailing = 0;
    hdr.flags.uncalibrated = 1;
#else
    hdr.flags.raw |= 0x20003;
    hdr.word1.raw = (uint16_t)hdr.word1.raw | (600 << 16);
#endif
    config_set(hdr);
    config_reapply_mode();
    dim.delay = 4000;
    dim.state = 0;
    calibration_init(0, 600, 0);
    dimmer_set_ramp(0, 10);
    break;
  }
}

bool dimmer_level_fault(int channel)
{
  if (channel != 0)
    return 0;
  return dim.level_fault;
}

bool dimmer_sync_fault(int channel)
{
  if (channel != 0)
    return 0;
  return dim.sync_fault;
}

void config_load_flags(void)
{
  config_header_t hdr = config_get();
  dim.uncalibrated = (hdr.flags.raw >> 17) & 1;
}
