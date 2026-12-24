/* adc.c - ADC acquisition (DMA, 5 regular channels) and mains measurement: load current
 * integration against the phase angle, supply voltage estimate, temperature input and
 * periodic ADC self-calibration.
 *
 * Reconstructed source; see gen3/docs/LAYOUT.md for provenance. */
#include <math.h>
#include <stdlib.h>
#include "main.h"
#include "app.h"

#define VREFINT_CAL (*(const uint16_t *)0x1FFF75AAUL)

/* Running average over 20 samples. */
typedef struct {
  int32_t raw;
  int32_t sum;
  int32_t count;
  int32_t avg;
  int32_t reserved[2];
} adc_avg_t;

/* Per-half-wave current integration. */
typedef struct {
  int32_t sample;
  int32_t abs_sum;
  int32_t count;
  int32_t abs_avg;
  double weighted;
  int32_t min;
  int32_t max;
  int32_t zero;
  int32_t zero_countdown;
  int32_t zero_sum;
  int32_t reserved;
} adc_current_t;

/* Result filter over 20 half-wave results. */
typedef struct {
  int32_t value;
  int32_t power;
  int32_t current;
  int32_t index;
  int32_t value_hist[20];
  int32_t abs_hist[20];
} adc_result_t;

static const float sine_deg[91] = {
  0.0f, 0.017452f, 0.034899f, 0.052336f, 0.069756f, 0.087156f, 0.104528f, 0.121869f,
  0.139173f, 0.156434f, 0.173648f, 0.190809f, 0.207912f, 0.224951f, 0.241922f, 0.258819f,
  0.275637f, 0.292372f, 0.309017f, 0.325568f, 0.34202f, 0.358368f, 0.374607f, 0.390731f,
  0.406737f, 0.422618f, 0.438371f, 0.45399f, 0.469472f, 0.48481f, 0.5f, 0.515038f,
  0.529919f, 0.544639f, 0.559193f, 0.573576f, 0.587785f, 0.601815f, 0.615661f, 0.62932f,
  0.642788f, 0.656059f, 0.669131f, 0.681998f, 0.694658f, 0.707107f, 0.71934f, 0.731354f,
  0.743145f, 0.75471f, 0.766044f, 0.777146f, 0.788011f, 0.798636f, 0.809017f, 0.819152f,
  0.829038f, 0.838671f, 0.848048f, 0.857167f, 0.866025f, 0.87462f, 0.882948f, 0.891007f,
  0.898794f, 0.906308f, 0.913545f, 0.920505f, 0.927184f, 0.93358f, 0.939693f, 0.945519f,
  0.951057f, 0.956305f, 0.961262f, 0.965926f, 0.970296f, 0.97437f, 0.978148f, 0.981627f,
  0.984808f, 0.987688f, 0.990268f, 0.992546f, 0.994522f, 0.996195f, 0.997564f, 0.99863f,
  0.999391f, 0.999848f, 1.0f,
};

static int32_t mains_vrms = 230;
static int32_t recal_timer = 6000;
static float recal_tref = -273.0f;

static uint32_t adc_cal;
static ADC_HandleTypeDef *adc_handle;
static uint32_t adc_samples[5];
uint32_t adc_reserved;
static adc_current_t cur_state;
static adc_result_t res_state;
static adc_avg_t supply_avg;
static adc_avg_t temp_avg;
static adc_avg_t vmon_avg;

static void avg_push(adc_avg_t *a)
{
  a->sum += a->raw;
  a->count++;
  if (a->count >= 20) {
    a->avg = a->sum / a->count;
    a->sum = 0;
    a->count = 0;
  }
}

static void adc_recalibrate(void)
{
  if (++recal_timer > 5999) {
    float t = ntc_temperature();
    if (recal_timer > 36000 || fabsf(recal_tref - t) > 5.0f) {
      recal_tref = t;
      debug_print("ADC recal. %s, temp %.2f\r\n",
                  HAL_ADCEx_Calibration_Start(adc_handle) == HAL_OK ? "OK" : "FAIL", (double)t);
      recal_timer = 0;
    }
  }
}

static void adc_conv_cplt(ADC_HandleTypeDef *hadc)
{
  (void)hadc;
  cur_state.sample = adc_cal * adc_samples[2] / adc_samples[3];
  if (cur_state.count < 120) {
    int32_t period = phase_period();
    int32_t pos = phase_position();
    int32_t half = period / 2;
    volatile int32_t angle;
    int32_t d;
    int32_t a;
    int32_t limit;

    if (pos > half)
      pos = period - pos;
    angle = pos * 90 / period;
    if (angle < 0 || angle > 90)
      while (1) {
      }
    d = cur_state.sample - cur_state.zero;
    a = abs(d);
    cur_state.abs_sum += a;
    cur_state.weighted += (double)((float)a * sine_deg[angle]);
    cur_state.count++;
    limit = cur_state.max;
    if (d > limit)
      cur_state.max = d;
    limit = cur_state.min;
    if (d < limit)
      cur_state.min = d;
  }
  supply_avg.raw = adc_cal * adc_samples[4] / adc_samples[3];
  avg_push(&supply_avg);
  vmon_avg.raw = adc_cal * adc_samples[0] / adc_samples[3];
  avg_push(&vmon_avg);
  temp_avg.raw = adc_cal * adc_samples[1] / adc_samples[3];
  avg_push(&temp_avg);
}

void adc_reset(int channel)
{
  if (channel == 0) {
    cur_state.zero_countdown = 100;
    cur_state.zero = 0;
    cur_state.zero_sum = 0;
    recal_timer = 6000;
    recal_tref = -273.0f;
  }
}

void adc_init(ADC_HandleTypeDef *hadc)
{
  adc_cal = VREFINT_CAL;
  if (hadc != NULL) {
    adc_handle = hadc;
    cur_state.zero_countdown = 100;
    cur_state.zero = 0;
    if (HAL_ADC_RegisterCallback(hadc, HAL_ADC_CONVERSION_COMPLETE_CB_ID, adc_conv_cplt) != HAL_OK)
      Error_Handler();
    adc_recalibrate();
    HAL_ADC_Start_DMA(hadc, adc_samples, 5);
  }
}

float adc_supply_peak(void)
{
  return (float)vmon_avg.avg * 3.0f * STES_VMON_SCALE / 4095.0f;
}

int32_t adc_supply_rms(void)
{
  if (dimmer_output_active() && dimmer_is_on(0))
    return mains_vrms;
  mains_vrms = (int32_t)(adc_supply_peak() / 1.414214f);
  return mains_vrms;
}

void adc_process(void)
{
  int32_t n, c;

  HAL_ADC_Stop_DMA(adc_handle);
  HAL_NVIC_DisableIRQ(DMA1_Channel1_IRQn);
  adc_recalibrate();

  n = cur_state.count;
  if (n != 0) {
    int32_t abs_avg;
    uint32_t offset;

    abs_avg = cur_state.abs_sum / n;
    cur_state.abs_avg = abs_avg;
    res_state.value = (int32_t)(cur_state.weighted * 10.0 / (double)n);
    offset = (-cur_state.min > cur_state.max) ? 25 : 5;
    res_state.value_hist[res_state.index] = res_state.value - offset;
    res_state.abs_hist[res_state.index] = abs_avg - (offset >> 1);
    if (++res_state.index >= 20) {
      int32_t i;
      int32_t sum;
      int32_t mean;

      res_state.index = 0;
      sum = 0;
      for (i = 0; i < 20; i++)
        sum += res_state.value_hist[i];
      mean = sum / 20;
      if (mean < 0)
        mean = 0;
      res_state.power = mean * adc_supply_rms() / STES_POWER_DIV;

      sum = 0;
      for (i = 0; i < 20; i++)
        sum += res_state.abs_hist[i];
      mean = sum / 20;
      if (mean < 0)
        mean = 0;
      res_state.current = mean * STES_CURRENT_MUL / 100;
    }
    cur_state.abs_sum = 0;
    cur_state.weighted = 0.0;
    cur_state.count = 0;
    cur_state.max = -4095;
    cur_state.min = 4095;
  }

  /*
   * Zero-offset calibration runs during the last 20 cycles of the countdown.
   * Its body is placed after the DMA restart: break leaves the block, and the
   * body jumps back to restart.  (This source shape gives the original block
   * layout; a goto into the body or a second copy of the restart does not, see
   * docs/LAYOUT.md.)
   */
  do {
    if (cur_state.zero_countdown != 0) {
      c = --cur_state.zero_countdown;
      if (c < 20)
        break;
    }
restart:
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    HAL_ADC_Start_DMA(adc_handle, adc_samples, 5);
    return;
  } while (0);

  /* zero-offset calibration: average abs_avg over the last 20 cycles */
  cur_state.zero_sum += cur_state.abs_avg;
  if (c == 0) {
    int32_t z = cur_state.zero_sum / 20;
    uint8_t ok = 0;
    if (z >= 1500 && z <= 3000) {
      cur_state.zero = z;
      ok = 1;
    }
    cur_state.zero_sum = 0;
    debug_print("New zero val is %d,%s in range\r\n", cur_state.zero, ok ? "" : " not");
  }
  goto restart;
}

int32_t adc_current(int channel)
{
  if (channel == 0 && cur_state.zero != 0)
    return res_state.current;
  return 0;
}

int32_t adc_power(int channel)
{
  if (channel == 0 && cur_state.zero != 0)
    return res_state.power;
  return 0;
}

int32_t adc_ch7_avg(void)
{
  return temp_avg.avg;
}

float adc_vbat(void)
{
  return (float)(supply_avg.avg * 3) * 3.0f / 4095.0f;
}

int32_t adc_ntc_raw(void)
{
  if (vmon_avg.raw < STES_NTC_LIMIT)
    return (int32_t)(STES_NTC_OFFSET - (double)vmon_avg.raw);
  return 0;
}
