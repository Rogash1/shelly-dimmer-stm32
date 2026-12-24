/*
 * output.c - output level control: ramping, gamma and calibration curve
 * (Gen3 LPSU, image 0x4af4-0x50f0)
 *
 * Reconstructed from the reference image; see analysis/LAYOUT.md for
 * provenance.  The requested level (0..1000) is ramped with a fixed slope,
 * mapped through the gamma curve and the 11 interface calibration points,
 * scaled to the calibrated maximum and handed to the phase controller.
 */
#include <math.h>
#include <string.h>
#include "main.h"
#include "app.h"

typedef struct {
  union {
    struct {
      uint8_t on;           /* 0x00 */
      uint8_t ramping;      /* 0x01 */
    };
    uint16_t state;
  };
  uint8_t pad2[2];
  float reserved;           /* 0x04 */
  float target;             /* 0x08 */
  float level;              /* 0x0c */
  int32_t command;          /* 0x10 */
  uint8_t calibrated;       /* 0x14 */
  uint8_t pad15[3];
  int32_t max_value;        /* 0x18 */
  calib_points_t points;    /* 0x1c */
  float slope;              /* 0x50 */
  float gamma;              /* 0x54 */
} output_t;

static volatile int32_t ramp_div = 20;
static output_t out;

static int output_set_target(int level)
{
  if (level <= 0) {
    out.target = 0;
    out.on = 0;
    debug_print("Lvl 0 ");
  } else {
    if (protection_active())
      return 0;
    if (level > 1000)
      level = 1000;
    out.target = level;
    debug_print("Lvl %d ", level);
    out.on = 1;
  }
  return 1;
}

uint8_t dimmer_is_on(int channel)
{
  if (channel != 0)
    return 0;
  return out.on;
}

int dimmer_set_level(int channel, int level)
{
  if (channel != 0)
    return 0;
  return output_set_target(level);
}

void dimmer_set_ramp(int channel, int ms)
{
  float slope;

  if (channel != 0)
    return;
  if (ms < STES_RAMP_MIN_MS)
    ms = STES_RAMP_MIN_MS;
  else if (ms > 2000)
    ms = 2000;
  ms += ms / 10;
  slope = 1000.0f / (5 * ms);
  if (out.slope == slope)
    return;
  out.slope = slope;
  debug_print("TD ch%d: %d.%d, slope %.1f ", 0, ms / 10, ms % 10, (double)slope);
}

void dimmer_set_gamma(int channel, float gamma)
{
  if (channel != 0)
    return;
  if (gamma < 0.4f)
    gamma = 0.4f;
  else if (gamma > 4.0f)
    gamma = 4.0f;
  if (out.gamma == gamma)
    return;
  debug_print("Gamma ch%d: %.1f ", 0, (double)gamma);
  out.gamma = gamma;
}

int dimmer_command(int channel, int level)
{
  if (channel != 0)
    return 0;
  if (dimmer_mode_flag(0))
    return 0;
  phase_overload_clear();
  out.command = level;
  return output_set_target(level);
}

int dimmer_measure(int channel)
{
  if (channel != 0)
    return 0;
  return out.command;
}

int dimmer_probe_level(int channel)
{
  int v;

  if (channel != 0)
    return 0;
  v = (int)(out.level + 0.5f);
  return v < 0 ? 0 : v;
}

int dimmer_get_level(int channel)
{
  return dimmer_probe_level(channel);
}

uint8_t dimmer_busy(int channel)
{
  if (channel != 0)
    return 0;
  return out.ramping;
}

int dimmer_output_active(void)
{
  return phase_edge_trailing();
}

void dimmer_slow_tick(void)
{
  float cur, tgt, slope, lvl, pct, gamma, scale, e, x0, x1, y0, y1;
  uint8_t ramping;
  int32_t d, v;

  if (ramp_div == 0)
    ramp_div = 20;
  d = --ramp_div;
  cur = out.level;
  tgt = out.target;
  ramping = out.ramping;

  if (cur != tgt) {
    if (!ramping) {
      out.ramping = 1;
      debug_print("%d:[\r\n", 0);
    } else if (d == 0) {
      slope = out.slope;
      if (cur < tgt)
        cur += slope;
      else
        cur -= slope;
      out.level = cur;
      if (out.level > 1000.0f)
        out.level = 1000.0f;
      else if (out.level < 0)
        out.level = 0;
      if (fabsf(tgt - out.level) < slope)
        out.level = tgt;

      lvl = out.level;
      if ((double)lvl < 0.01) {
        phase_set_level(0, 0);
      } else {
        if (!out.calibrated) {
          v = (int)(lvl + 0.5f);
        } else {
          pct = lvl / 10.0f;
          gamma = out.gamma;
          if (gamma < 0.4f)
            gamma = 0.4f;
          else if (gamma > 4.0f)
            gamma = 4.0f;
          scale = pow(100.0, gamma) / 100.0;
          e = pow(pct, gamma) / scale;
          if ((double)e < 0.01) {
            lvl = 0;
          } else {
            x0 = 0;
            if (e < 10.0f) {
              y0 = out.points.pt[0]; y1 = out.points.pt[1]; x1 = 10.0f;
            } else if (e < 20.0f) {
              y0 = out.points.pt[1]; y1 = out.points.pt[2]; x1 = 20.0f; x0 = 10.0f;
            } else if (e < 30.0f) {
              y0 = out.points.pt[2]; y1 = out.points.pt[3]; x1 = 30.0f; x0 = 20.0f;
            } else if (e < 40.0f) {
              y0 = out.points.pt[3]; y1 = out.points.pt[4]; x1 = 40.0f; x0 = 30.0f;
            } else if (e < 50.0f) {
              y0 = out.points.pt[4]; y1 = out.points.pt[5]; x1 = 50.0f; x0 = 40.0f;
            } else if (e < 60.0f) {
              y0 = out.points.pt[5]; y1 = out.points.pt[6]; x1 = 60.0f; x0 = 50.0f;
            } else if (e < 70.0f) {
              y0 = out.points.pt[6]; y1 = out.points.pt[7]; x1 = 70.0f; x0 = 60.0f;
            } else if (e < 80.0f) {
              y0 = out.points.pt[7]; y1 = out.points.pt[8]; x1 = 80.0f; x0 = 70.0f;
            } else if (e < 90.0f) {
              y0 = out.points.pt[8]; y1 = out.points.pt[9]; x1 = 90.0f; x0 = 80.0f;
            } else {
              y0 = out.points.pt[9]; y1 = out.points.pt[10]; x1 = 100.0f; x0 = 90.0f;
            }
            if (y1 > 1000.0f && y0 > 1000.0f) {
              lvl = 1000.0f;
            } else {
              if (y0 < 0)
                y0 = 0;
              if (y1 > 1000.0f)
                y1 = 1000.0f;
              lvl = (e - x0) * ((y1 - y0) / (x1 - x0)) + y0;
              if (lvl > 1000.0f)
                lvl = 1000.0f;
            }
          }
          v = (int)lvl;
        }
        v = (v * out.max_value + 500) / 1000;
        phase_set_level(0, (v * phase_max_delay() + 500) / 1000);
      }
    }
  } else if (ramping) {
    out.ramping = 0;
    debug_print("]:%d Lvhw %d\r\n", 0, phase_get_level(0));
  }
}

void calibration_init(int channel, uint16_t value, uint8_t enable)
{
  if (channel != 0)
    return;
  out.reserved = 0;
  out.target = 0;
  out.calibrated = enable;
  out.max_value = value;
  out.state = 0;
  memcpy(&out.points, config_points(0), sizeof(out.points));
  out.slope = 6.1f;
  out.gamma = 1.0f;
}
