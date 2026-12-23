/* watchdog.c - independent watchdog service: the IWDG is only refreshed when the
 * application has reported a healthy main loop since the last period.
 *
 * Reconstructed source; see gen3/docs/LAYOUT.md for provenance. */
#include "main.h"
#include "app.h"

static int32_t wd_elapsed;
static IWDG_HandleTypeDef *wd_handle;
static uint8_t wd_ok;
static int32_t wd_period;

void watchdog_fault(int fault)
{
  if (fault == 0)
    wd_ok = 1;
}

void watchdog_tick(uint32_t dt)
{
  if (dt - 1 < 1000 && wd_period != 0) {
    int32_t t = wd_elapsed + (int32_t)dt;
    if (t <= wd_period) {
      wd_elapsed = t;
      return;
    }
    wd_elapsed = 0;
    if (wd_ok) {
      wd_ok = 0;
      if (wd_handle != NULL)
        HAL_IWDG_Refresh(wd_handle);
    }
  }
}

void watchdog_init(IWDG_HandleTypeDef *h)
{
  wd_handle = h;
  wd_period = 3071;
}
