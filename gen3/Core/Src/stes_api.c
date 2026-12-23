/*
 * stes_api.c - API layer between the host protocol and the dimmer modules
 * (Gen3 LPSU, image 0x50f0-0x5194)
 *
 * Reconstructed from the reference image; see analysis/LAYOUT.md for
 * provenance.  A separate translation unit: the reference calls these
 * wrappers instead of inlining them.
 */
#include "main.h"
#include "app.h"

void stes_set_ramp(int channel, int ms)
{
  if (!dimmer_mode_flag(channel))
    dimmer_set_ramp(channel, ms);
}

void stes_set_gamma(int channel, int gamma50)
{
  if (!dimmer_mode_flag(channel))
    dimmer_set_gamma(channel, gamma50 / 50.0f);
}

int stes_set_level(int channel, int level)
{
  return dimmer_command(channel, level);
}

int stes_fault(void)
{
  return 0;
}

uint16_t stes_get_param(void)
{
  return config_get_param();
}

void stes_set_param(uint16_t value)
{
  config_set_param(value);
}

uint8_t stes_overtemp(void)
{
  return overtemp_active();
}

uint8_t stes_overload(void)
{
  return phase_overload();
}

bool stes_protection(void)
{
  return protection_latched();
}

bool stes_sync_error(void)
{
  return sync_lost() || dimmer_sync_fault(0);
}

uint8_t stes_level_fault(int channel)
{
  return dimmer_level_fault(channel);
}

void stes_reset_faults(void)
{
  pc15_pulse_start();
  phase_overload_clear();
  sync_lost_clear();
}
