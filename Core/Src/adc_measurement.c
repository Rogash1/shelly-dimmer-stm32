/**
 * @file    adc_measurement.c
 * @brief   ADC capture (1000 samples per DMA run, synchronised to the zero
 *          cross), start-up calibration, power estimate and load supervision.
 *
 * Input modes (adc_select_wait()):
 *   0  no channel
 *   1  channel 5 (PA5)            mains voltage peak (adc_initial_cal2)
 *   2  channels 5 + 7 (PA5, PA7)  zero-cross input detection (adc_initial_cal3)
 *   3  channel 3 (PA3)            mean value in mV -> measured_mv
 *   4  channel 8 (PB0)            load current -> power estimate (normal run)
 *   5  channel 8 (PB0)            current sensor offset (adc_initial_cal1)
 * Only PA5/PA7 are switched to analog mode by HAL_ADC_MspInit().  The signal
 * names (voltage, current, power) are interpretations from the arithmetic,
 * not verified against the board schematic.
 *
 * Capture state (adc_state): 0 idle, 1 capture requested, 2 waiting for the
 * DMA buffer, 3 processing.  A requested capture starts at the next
 * qualified zero cross with level 0 (adc_edge()).
 *
 * Electrical protection preserved from the original: adc_peak_tick() latches
 * protection bit 4 (over-current) when the current peak stays near the ADC
 * full scale for more than 9 consecutive captures in leading-edge mode.
 *
 * NOTE: global variable names sort in SRAM address order, see main.c.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "dimmer.h"
#include "uart_protocol.h"
#include "adc_measurement.h"

/* .data, SRAM 0x20000014 */
float mains_voltage = 220.0f;           /**< RMS mains voltage estimate (V) */

/* .bss, SRAM 0x20000774..0x20000f8b */
uint16_t adc_buffer[1000];              /**< DMA sample buffer */
int16_t adc_calibration;                /**< ADC calibration factor, added to samples */
volatile uint8_t adc_capture_request;   /**< start DMA at next zero cross */
volatile uint16_t adc_counter;          /**< reset at capture start (unused otherwise) */
volatile uint32_t adc_input_mode;       /**< current input mode 0..5 */
volatile uint8_t adc_input_pending;     /**< mode changed: discard next capture */
volatile uint8_t adc_ready;             /**< DMA buffer complete */
volatile uint8_t adc_running;           /**< DMA capture in progress */
volatile uint32_t adc_state;            /**< capture state 0..3 */
volatile SoftwareTimer adc_timeout;     /**< adc_wait() timeout */
uint8_t adc_window_count;               /**< captures in the current shape window */
uint16_t measured_mv;                   /**< input mode 3 result in mV */
float offset_voltage;                   /**< current sensor offset (V) */
uint16_t quiescent_level;               /**< current sensor offset (raw counts) */
uint8_t shape_detected;                 /**< waveform shape seen in last window */
uint32_t smoothed_power;                /**< average of 16 power estimates */
uint8_t spike_count;                    /**< consecutive over-current captures */
uint8_t waveform_hits;                  /**< shape hits in the current window */
WeightedAccumulator weighted_accum;     /**< running sum for smoothed_power */
double *volatile weights;               /**< sine weights, one per 16-sample group */

/* ---------------------------------------------------------------------------
 * Buffer statistics (one mains period: 952 samples at 50 Hz, 793 at 60 Hz)
 * ------------------------------------------------------------------------- */

/** Mean of one mains period of calibrated samples. */
uint16_t adc_mean(void)
{
    int n = mains_state.frequency == 60 ? 793 : 952;
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        sum += adc_buffer[i];
        sum += adc_calibration;
    }
    return sum / n;
}

/** adc_mean() in volts (3.3 V reference, 12 bit). */
float adc_scaled_mean(void)
{
    return (float)(((double)(int)adc_mean() * 3.3) / 4096.0);
}

/** Maximum calibrated sample of one mains period. */
uint16_t adc_max(void)
{
    int n = mains_state.frequency == 60 ? 793 : 952;
    uint16_t max = 0;
    for (int i = 0; i < n; i++) {
        uint16_t v = adc_buffer[i] + adc_calibration;
        if (max < v) max = v;
    }
    return max;
}

/** Mean of every second sample starting at @p offset (two interleaved channels). */
uint16_t adc_half_mean(int offset)
{
    unsigned n;
    if (mains_state.frequency == 60) n = 793;
    else n = 952;
    int count = 0;
    uint32_t sum = 0;
    for (int i = 0; i < (int)(n >> 1); i += 2) {
        sum += adc_buffer[i + offset];
        sum += adc_calibration;
        count++;
    }
    return sum / count;
}

/** Average 16 power estimates into smoothed_power. */
void adc_accumulate(double v)
{
    weighted_accum.sum += v;
    if (++weighted_accum.count > 15) {
        smoothed_power = (uint32_t)(weighted_accum.sum * 0.0625);
        weighted_accum.count = 0;
        weighted_accum.sum = 0;
    }
}

/* ---------------------------------------------------------------------------
 * Load supervision (leading-edge mode, level >= 200 only)
 * ------------------------------------------------------------------------- */

/**
 * Waveform shape test on samples [begin, end): ratio of the peak (above the
 * offset) to the mean of the 50 samples starting @p offset after the peak.
 * @return 1 if the ratio is at least @p threshold (a narrow current spike).
 */
uint32_t adc_shape(int16_t begin, int16_t end, uint16_t offset, uint16_t threshold, int unused)
{
    (void)unused;
    uint16_t peak = 0, pos = 0;
    for (int i = begin; i < end; i++) {
        uint32_t v = adc_buffer[i];
        if (v >= peak) {
            pos = i;
            peak = v;
        }
    }
    uint16_t numerator;
    if (quiescent_level < peak) numerator = peak - quiescent_level;
    else numerator = 1;
    uint32_t sum = 0;
    uint16_t n = 0;
    uint16_t first = pos + offset;
    for (int i = first; i <= first + 49 && i < end; i++) {
        sum += adc_buffer[i];
        n++;
    }
    if (n != 0) sum /= n;
    uint32_t denom;
    if (quiescent_level < sum) denom = sum - quiescent_level;
    else denom = 1;
    uint16_t ratio = numerator / denom;
    if (ratio >= threshold) return 1;
    return 0;
}

/** Evaluate adc_shape() over windows of 3 captures -> shape_detected (poll flag bit 1). */
void adc_shape_tick(void)
{
    if (mains_state.slot_mode != 1 || gate_level <= 199) {
        waveform_hits = 0;
        shape_detected = 0;
        return;
    }
    if (adc_shape(200, 400, 30, 3, 0)) waveform_hits++;
    if (++adc_window_count > 2) {
        shape_detected = waveform_hits != 0;
        adc_window_count = 0;
        waveform_hits = 0;
    }
}

/** Largest absolute deviation of a calibrated sample from the sensor offset. */
uint16_t adc_peak_deviation(void)
{
    uint16_t peak = 0;
    for (int i = 0; i < 1000; i++) {
        int deviation = adc_buffer[i] + adc_calibration - quiescent_level;
        uint16_t v = __builtin_abs(deviation);
        if (peak < v) peak = v;
    }
    return peak;
}

/**
 * Over-current protection: a peak deviation of at least (3600 - offset)
 * counts for more than 9 consecutive captures latches protection bit 4.
 */
void adc_peak_tick(void)
{
    if (mains_state.slot_mode != 1 || gate_level <= 199) {
        spike_count = 0;
        return;
    }
    if (adc_peak_deviation() >= (uint16_t)(3600 - quiescent_level)) {
        if (spike_count < 100) spike_count++;
    } else {
        spike_count = 0;
    }
    if (spike_count > 9) {
        spike_count = 0;
        protection_flags |= 16;
    }
}

/**
 * Power estimate of one capture: per 16-sample group the current amplitude
 * |mean - offset| (V) is weighted with sin() of the group phase and scaled by
 * the mains voltage; the absolute terms are summed.  Also runs the load
 * supervision.
 */
double adc_weighted_sum(void)
{
    int groups = mains_state.frequency == 60 ? 50 : 60;
    uint32_t sum = 0;
    int n = 0;
    int group = 0;
    double result = 0;
    for (int i = 0; i < 1000 && group < groups; i++) {
        sum += adc_buffer[i];
        sum += adc_calibration;
        n++;
        if (n > 15) {
            double x = (double)sum * 0.0625 - (uint32_t)quiescent_level;
            x = __builtin_fabs(x) * 3.3 / 4096.0;
            double weight = weights[group];
            double term = x * weight;
            term = (double)mains_voltage * term;
            result += __builtin_fabs(term);
            group++;
            n = 0;
            sum = 0;
        }
    }
    adc_shape_tick();
    adc_peak_tick();
    return result;
}

/** Evaluate a completed capture according to the input mode; re-arm modes 3/4. */
void adc_process(void)
{
    if (adc_input_pending) {
        adc_input_pending = 0;
        adc_state = 1;
        return;
    }
    switch (adc_input_mode) {
    case 1:
        adc_state = 0;
        break;
    case 2:
        adc_state = 0;
        break;
    case 3:
        measured_mv = (double)adc_scaled_mean() * 1000.0;
        adc_state = 1;
        break;
    case 4:
        adc_accumulate(adc_weighted_sum());
        adc_state = 1;
        break;
    case 5:
        adc_state = 0;
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------------------
 * Channel selection and DMA capture
 * ------------------------------------------------------------------------- */

/** Add @p channel to the conversion sequence. @return 1 on success. */
uint32_t adc_select(uint32_t channel)
{
    ADC_ChannelConfTypeDef ch;
    memset(&ch, 0, sizeof(ch));
    ch.Channel = channel;
    ch.Rank = ADC_RANK_CHANNEL_NUMBER;
    ch.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
    HAL_StatusTypeDef status = HAL_ADC_ConfigChannel(&hadc, &ch);
    if (status == HAL_OK) return status + 1;
    else return 0;
}

/** Remove @p channel from the conversion sequence. @return 1 on success. */
uint32_t adc_unselect(uint32_t channel)
{
    ADC_ChannelConfTypeDef ch;
    memset(&ch, 0, sizeof(ch));
    ch.Channel = channel;
    ch.Rank = ADC_RANK_NONE;
    HAL_StatusTypeDef status = HAL_ADC_ConfigChannel(&hadc, &ch);
    if (status == HAL_OK) return status + 1;
    else return 0;
}

/** Start a 1000-sample DMA capture into adc_buffer. */
void adc_dma_start(void)
{
    adc_capture_request = 0;
    adc_running = 1;
    adc_counter = 0;
    HAL_ADC_Start_DMA(&hadc, (uint32_t *)adc_buffer, 1000);
}

/** Stop the ADC and mark the buffer as complete. */
void adc_dma_stop(void)
{
    HAL_ADC_Stop_IT(&hadc);
    adc_running = 0;
    adc_ready = 1;
}

/** Wait (max. 100 ms) for a running capture, then switch to input @p mode. */
void adc_select_wait(uint32_t mode)
{
    SoftwareTimer t;
    software_timer_start(&t, 100);
    while (adc_running != 0 && !software_timer_ready(&t)) {
    }
    adc_dma_stop();
    switch (mode) {
    case 1:
        adc_unselect(ADC_CHANNEL_7);
        adc_unselect(ADC_CHANNEL_3);
        adc_unselect(ADC_CHANNEL_8);
        adc_select(ADC_CHANNEL_5);
        break;
    case 2:
        adc_unselect(ADC_CHANNEL_3);
        adc_unselect(ADC_CHANNEL_8);
        adc_select(ADC_CHANNEL_7);
        adc_select(ADC_CHANNEL_5);
        break;
    case 3:
        adc_unselect(ADC_CHANNEL_5);
        adc_unselect(ADC_CHANNEL_7);
        adc_unselect(ADC_CHANNEL_8);
        adc_select(ADC_CHANNEL_3);
        break;
    case 4:
    case 5:
        adc_unselect(ADC_CHANNEL_5);
        adc_unselect(ADC_CHANNEL_7);
        adc_unselect(ADC_CHANNEL_3);
        adc_select(ADC_CHANNEL_8);
        break;
    case 0:
        adc_unselect(ADC_CHANNEL_5);
        adc_unselect(ADC_CHANNEL_7);
        adc_unselect(ADC_CHANNEL_3);
        adc_unselect(ADC_CHANNEL_8);
        break;
    default:
        break;
    }
    adc_input_mode = mode;
}

void adc_set_state(uint32_t s)
{
    adc_state = s;
}

uint8_t adc_get_state(void)
{
    return adc_state;
}

/** Qualified zero cross with level @p p: start a requested capture on level 0. */
void adc_edge(int p)
{
    if (p == 0 && adc_capture_request) adc_dma_start();
}

/** Advance the capture state machine (main loop and adc_wait()). */
void adc_poll(void)
{
    if (adc_state != 0) {
        if (adc_state == 1 && adc_running == 0) {
            adc_capture_request = 1;
            adc_state = 2;
        }
        if (adc_state == 2 && adc_ready != 0) {
            adc_ready = 0;
            adc_state = 3;
            adc_process();
        }
    }
}

/**
 * Run the capture state machine (and serve the host) until the state returns
 * to idle or @p ticks ms elapse.  @return 1 when idle was reached, 0 on timeout.
 */
uint32_t adc_wait(uint16_t ticks)
{
    software_timer_start(&adc_timeout, ticks);
    do {
        uint8_t s = adc_get_state();
        if (!s) return s + 1;
        adc_poll();
        uart_dispatch();
    } while (!software_timer_ready(&adc_timeout));
    return 0;
}

/* ---------------------------------------------------------------------------
 * Start-up calibration (called once from main(), in the order cal1, 2, 3)
 * ------------------------------------------------------------------------- */

/**
 * Zero-cross input detection: compare the voltage on PA5 and PA7 (interleaved
 * capture).  If they differ by more than 10 V and PA7 carries at least
 * mains_voltage / 1.3, the zero cross is taken from PB2 instead of PB7.
 */
void adc_initial_cal3(void)
{
    uint32_t sums[2];
    memset(sums, 0, sizeof sums);
    active_input.input_select = 0;
    adc_select_wait(2);
    adc_set_state(1);
    adc_wait(100);
    for (int i = 0; i < 4; i++) {
        adc_set_state(1);
        if (!adc_wait(100)) return;
        sums[0] += adc_half_mean(0);
        sums[1] += adc_half_mean(1);
    }
    sums[0] >>= 2;
    sums[1] >>= 2;
    float a = (float)(((double)sums[0] * 3.3 / 4096.0 - offset_voltage) * 2210.0 / 10.0);
    float b = (float)(((double)sums[1] * 3.3 / 4096.0 - offset_voltage) * 2210.0 / 10.0);
    if (__builtin_fabsf(a - b) > 10.0f && b > mains_voltage / 1.3)
        active_input.input_select = 1;
}

/**
 * Mains voltage: peak of 4 captures on PA5, scaled by the 221:1 divider and
 * converted to RMS.  Keeps the 220 V default if a capture times out.
 */
void adc_initial_cal2(void)
{
    adc_select_wait(1);
    uint16_t peak = 0;
    for (int i = 0; i < 4; i++) {
        adc_set_state(1);
        if (!adc_wait(100)) return;
        uint16_t v = adc_max();
        if (peak < v) peak = v;
    }
    float scale = (float)((((double)(int32_t)peak * 3.3) / 4096.0 - offset_voltage) * 2210.0 / 10.0);
    *(volatile float *)&mains_voltage = scale;   /* the original stores the peak first */
    mains_voltage = (float)((double)scale / 1.4142135623730951);
}

/**
 * Current sensor offset: wait (max. 500 ms) until the mean exceeds 1.5 V,
 * then average 8 captures.  Falls back to 1.65 V below 1.0 V.
 */
void adc_initial_cal1(void)
{
    SoftwareTimer t;
    adc_select_wait(5);
    software_timer_start(&t, 500);
    quiescent_level = 0;
    while ((double)(int)quiescent_level * 3.3 / 4096.0 < 1.5) {
        adc_set_state(1);
        adc_wait(100);
        if (software_timer_ready(&t)) return;
        quiescent_level = adc_mean();
    }
    uint32_t sum = 0;
    for (int i = 0; i < 8; i++) {
        adc_set_state(1);
        adc_wait(100);
        sum += adc_mean();
    }
    quiescent_level = sum >> 3;
    offset_voltage = (float)((double)(int)quiescent_level * 3.3 / 4096.0);
    if (offset_voltage < 1.0f) offset_voltage = 1.65f;
}

/** Allocate and fill the sine weights for one mains period (60 or 50 groups). */
void adc_make_weights(void)
{
    int count = mains_state.frequency == 60 ? 50 : 60;
    weights = malloc((count + 2) * sizeof(double));
    double step = (360.0 / count) * 3.14159265358979323846 / 180.0;
    double angle = 0;
    for (int i = 0; i < count; i++) {
        unsigned offset = i * sizeof(double);
        *(double *)((char *)weights + offset) = sin(angle);
        angle += step;
    }
}
