/* Phase control (link group B).
 *
 * TIM3 runs one mains half-wave per period; its four output-compare channels
 * switch the gate driver (channel 1 on, channel 2 off), drive the per-half-wave
 * housekeeping (channel 3) and mark the zero crossing (channel 4).  TIM2 is a
 * free-running counter that measures the mains period between comparator
 * edges.  COMP1/COMP2 detect the zero crossing for the two wiring variants
 * ("l-n" and "l-o"); only the comparator of the selected variant runs.
 */
#include "main.h"
#include "app.h"
#include <stdlib.h>

/* .data */
static volatile uint8_t level_update = 1;  /* level_req changed: apply at next channel 3 */
static uint8_t mode = 2;  /* 0 both sides, 1 leading, 2 trailing edge */
static int32_t period_shown = 1000;
static int32_t period_ticks = 1000;  /* half-wave in TIM3 ticks */
static int32_t period_update = 1000;  /* measured, averaged */
static bool wiring_lo = 1;  /* wiring: 1 = "l-o" (COMP2), 0 = "l-n" (COMP1) */
static int32_t zc_delay = 40;  /* zero-cross detector delay */
static int32_t zc_margin = 40;  /* minimum distance to the zero crossing */

/* .bss */
static int32_t cvp_holdoff;
static volatile uint8_t edge_seen;
static int32_t edge_timeout;
static int32_t level_hw;  /* level applied to the timer */
static int32_t level_req;  /* requested level */
static COMP_HandleTypeDef *ln_comp;
static COMP_HandleTypeDef *lo_comp;
static uint8_t monitor_seen;
static uint8_t output_ln;
static bool pending_adc;
static TIM_HandleTypeDef *period_timer;
static int32_t phase_lost_count;
static int32_t probe_value;
static uint8_t samples_full;
static int32_t samples_idx;
static int32_t samples_ticks[20];
static uint32_t sync_edge_tick;
static int32_t sync_shift;
static int32_t sync_step;
static TIM_HandleTypeDef *tim_phase;
static uint8_t tripped;

static const char *const mode_names[] = {"BothSide", "Leading", "Trailing"};

static void phase_apply(void)
{
  int32_t lvl = level_hw;
  uint8_t m = mode;
  int32_t per = period_ticks;
  int32_t on, off;

  switch (m)
  {
  case 0:
    on = per / 2 + lvl;
    if (on > per - zc_margin)
      on = per - zc_margin;
    off = per / 2 - lvl;
    if (off < zc_margin)
      off = zc_margin;
    break;
  case 1:
    on = lvl * 2 + zc_margin;
    if (on > per - zc_margin)
      on = per - zc_margin;
    off = zc_margin;
    break;
  case 2:
    on = per - zc_margin;
    off = per - (lvl * 2 + zc_margin);
    if (off < zc_margin)
      off = zc_margin;
    break;
  default:
    on = 0;
    off = 0;
    break;
  }
  uint32_t uon = on + zc_delay, uoff;
  if ((int32_t)uon > per)
    uon -= per;
  uoff = off + zc_delay;
  {
    TIM_TypeDef *t = tim_phase->Instance;
    int32_t zc;
    t->CCR1 = uon;
    if ((int32_t)uoff > per)
      uoff -= per;
    t->CCR2 = uoff;
    zc = zc_delay;
    if (zc_delay > per)
      zc = zc_delay - per;
    t->CCR4 = zc;
    t->CCR3 = zc_delay;
  }
}

static void phase_clamp(int32_t *v)
{
  if (*v < 0)
    *v = 0;
  if (*v > period_ticks / 2 - zc_margin)
    *v = period_ticks / 2 - zc_margin;
}

static void phase_period_elapsed(TIM_HandleTypeDef *htim)
{
  (void)htim;
}

static void phase_update_mode(void)
{
  sync_step = (mode != 0) + 1;
  phase_clamp(&level_req);
  level_hw = level_req;
  phase_apply();
}

static void phase_capture(TIM_HandleTypeDef *htim)
{
  volatile int32_t cnt;
  if (htim)
  {
    cnt = htim->Instance->CNT;
    htim->Instance->CNT = 0;
    if (cnt > 1950 && cnt < 2050)
    {
      samples_ticks[samples_idx++] = cnt;
      if (samples_idx > 19)
      {
        samples_idx = 0;
        samples_full = 1;
      }
    }
  }
}

static void phase_oc_elapsed(TIM_HandleTypeDef *htim)
{
  switch (htim->Channel)
  {
  case HAL_TIM_ACTIVE_CHANNEL_1:
    if (mode == 0)
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    else if (level_hw > 4)
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    if (level_hw > 149)
    {
      int32_t excess;
      if (cvp_holdoff)
      {
        cvp_holdoff--;
        break;
      }
      excess = adc_ntc_raw();
      if (excess <= 0)
        break;
      if (tim_phase)
      {
        level_hw -= excess;
        phase_clamp(&level_hw);
        if (level_req > level_hw)
          level_req = level_hw;
        phase_apply();
      }
      tripped = 1;
      cvp_holdoff = 4;
      if (!dimmer_test_active())
        probe_value = excess;
    }
    break;
  case HAL_TIM_ACTIVE_CHANNEL_2:
    if (period_ticks / 2 > level_hw)
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    break;
  case HAL_TIM_ACTIVE_CHANNEL_3:
    if (level_update)
    {
      level_hw = level_req;
      phase_apply();
      level_update = 0;
    }
    HAL_GPIO_TogglePin(GPIOB, GPIO_PIN_3);
    watchdog_fault(0);
    pending_adc = 1;
    if (edge_timeout > 0)
      edge_timeout--;
    if (sync_shift > -60)
      sync_shift--;
    break;
  default:
    break;
  }
}

void phase_request(int32_t level)
{
  if (tim_phase && (!tripped || level <= level_req))
  {
    phase_clamp(&level);
    if (level != level_req)
    {
      level_req = level;
      level_update = 1;
    }
  }
}

void phase_set_level(int channel, int value)
{
  if (channel == 0)
    phase_request(value);
}

int phase_get_level(int channel)
{
  int r = 0;
  if (channel == 0)
    r = level_hw;
  return r;
}

const char *phase_mode_name(void)
{
  const char *s = "n/a";
  if (mode <= 2)
    s = mode_names[mode];
  return s;
}

void phase_set_mode(int m)
{
  if (tim_phase)
  {
    mode = m;
    phase_update_mode();
    debug_print("Set %s\r\n", phase_mode_name());
  }
}

int phase_edge_trailing(void)
{
  return wiring_lo;
}

int32_t phase_position(void)
{
  int32_t r = 0;
  if (tim_phase)
    r = tim_phase->Instance->CNT;
  return r;
}

int32_t phase_period(void)
{
  return period_ticks;
}

int phase_max_delay(void)
{
  return period_ticks / 2 - zc_margin;
}

uint8_t phase_overload(void)
{
  return tripped;
}

void phase_overload_clear(void)
{
  tripped = 0;
}

bool zero_cross_present(void)
{
  return sync_shift > 40;
}

static void phase_sync(TIM_HandleTypeDef *htim)
{
  volatile int32_t cnt;
  volatile int32_t d;
  TIM_TypeDef *t;
  int32_t step;
  int32_t per;

  if (!htim)
    return;
  t = htim->Instance;
  cnt = t->CNT;
  d = 0;
  step = zero_cross_present() ? 6 : 12;
  per = period_ticks;
  if (per / 2 < cnt)
  {
    uint32_t s, c;
    d = per - cnt;
    s = d;
    c = cnt;
    if ((int32_t)s > step)
      s = step;
    t->CNT = s + c;
  }
  else
  {
    int32_t x;
    d = cnt;
    x = d;
    if (step > x)
      step = x;
    while (step--)
    {
      if (cnt == 0)
        cnt = per;
      cnt--;
      t->CNT = cnt;
    }
  }
  if (d <= 60)
  {
    if (sync_shift < 60)
      sync_shift += sync_step * 2;
  }
  else if (sync_shift >= -59)
    sync_shift -= sync_step;
}

static void phase_comp_lo(COMP_HandleTypeDef *hcomp)
{
  edge_timeout = 10;
  if (wiring_lo)
  {
    uint32_t now = HAL_GetTick();
    int32_t d = abs((int32_t)(now - sync_edge_tick));
    sync_edge_tick = now;
    if (d > 7)
    {
      uint32_t csr = hcomp->Instance->CSR;
      uint8_t m = mode;
      if (csr & COMP_CSR_VALUE)
      {
        if (m != 1)
        {
          phase_capture(period_timer);
          phase_sync(tim_phase);
          edge_seen = 1;
        }
        else if (!edge_seen)
        {
          phase_sync(tim_phase);
          edge_seen = m;
        }
      }
      else if (m != 2)
      {
        phase_capture(period_timer);
          phase_sync(tim_phase);
          edge_seen = 1;
      }
      else if (!edge_seen)
      {
        phase_sync(tim_phase);
        edge_seen = 1;
      }
    }
  }
}

static void phase_comp_ln(COMP_HandleTypeDef *hcomp)
{
  if (!wiring_lo)
  {
    uint32_t csr = hcomp->Instance->CSR;
    if (csr & COMP_CSR_VALUE)
    {
      if (!output_ln)
      {
        output_ln = 1;
        if (mode != 1)
        {
          phase_capture(period_timer);
          phase_sync(tim_phase);
        }
      }
    }
    else if (output_ln)
    {
      output_ln = csr & COMP_CSR_VALUE;
      if (mode != 2)
      {
        phase_capture(period_timer);
        phase_sync(tim_phase);
      }
    }
  }
}

bool phase_ready(void)
{
  return edge_timeout != 0;
}

void phase_monitor(void)
{
  HAL_NVIC_DisableIRQ(TIM3_IRQn);
  if (monitor_seen != edge_seen)
  {
    monitor_seen = edge_seen;
    if (edge_seen)
      phase_lost_count = 0;
  }
  HAL_NVIC_EnableIRQ(TIM3_IRQn);
  if (phase_lost_count > 12)
    edge_seen = 0;
  else
    phase_lost_count++;

  if (period_update != period_shown)
  {
    debug_print("P: %d\r\n", period_update);
    period_shown = period_update;
  }
  if (abs(period_update - period_ticks) > 1)
  {
    period_ticks = period_update;
    tim_phase->Instance->ARR = period_update;
    phase_clamp(&level_req);
    phase_clamp(&level_hw);
    phase_apply();
    debug_print(".");
  }
}

void phase_poll(void)
{
  if (pending_adc)
  {
    pending_adc = 0;
    adc_process();
  }
  if (probe_value)
  {
    debug_print("CVP: raw %d, new lvhw %d\r\n", probe_value, level_hw);
    probe_value = 0;
  }
  if (samples_full)
  {
    int32_t sum = 0;
    int i;
    for (i = 0; i < 20; i++)
      sum += samples_ticks[i];
    period_update = sum / 40;
    samples_full = 0;
  }
}

void phase_toggle_edge(void)
{
  wiring_lo = !wiring_lo;
  if (wiring_lo)
  {
    HAL_COMP_Stop(ln_comp);
    zc_delay = STES_ZC_DELAY_LO;
    HAL_COMP_Start(lo_comp);
    zc_margin = 40;
  }
  else
  {
    HAL_COMP_Stop(lo_comp);
    zc_delay = STES_ZC_DELAY_LN;
    HAL_COMP_Start(ln_comp);
    zc_margin = 4;
  }
  phase_update_mode();
  debug_print("Syncro %s!\r\n", wiring_lo ? "l-o" : "l-n");
}

void phase_init(TIM_HandleTypeDef *htim_ph, TIM_HandleTypeDef *htim_fr,
                COMP_HandleTypeDef *hcomp_a, COMP_HandleTypeDef *hcomp_b)
{
  tim_phase = htim_ph;
  period_timer = htim_fr;
  ln_comp = hcomp_a;
  lo_comp = hcomp_b;
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
  if (HAL_TIM_RegisterCallback(htim_ph, HAL_TIM_PERIOD_ELAPSED_CB_ID, phase_period_elapsed) != HAL_OK)
    Error_Handler();
  if (HAL_TIM_RegisterCallback(htim_ph, HAL_TIM_OC_DELAY_ELAPSED_CB_ID, phase_oc_elapsed) != HAL_OK)
    Error_Handler();
  if (HAL_COMP_RegisterCallback(hcomp_a, HAL_COMP_TRIGGER_CB_ID, phase_comp_ln) != HAL_OK)
    Error_Handler();
  if (HAL_COMP_RegisterCallback(hcomp_b, HAL_COMP_TRIGGER_CB_ID, phase_comp_lo) != HAL_OK)
    Error_Handler();
  HAL_TIM_OC_Start_IT(htim_ph, TIM_CHANNEL_1);
  HAL_TIM_OC_Start_IT(htim_ph, TIM_CHANNEL_2);
  HAL_TIM_OC_Start_IT(htim_ph, TIM_CHANNEL_3);
  HAL_TIM_OC_Start_IT(htim_ph, TIM_CHANNEL_4);
  HAL_TIM_Base_Start_IT(htim_fr);
  if (wiring_lo == 0)
    HAL_COMP_Start(ln_comp);
  else
    HAL_COMP_Start(lo_comp);
  phase_update_mode();
}
