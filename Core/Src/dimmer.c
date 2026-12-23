/**
 * @file    dimmer.c
 * @brief   Phase-cut control, brightness calibration, mains frequency
 *          supervision, fades and relative dimming.
 *
 * Gate outputs PA12 (TIM2) and PA11 (TIM3) are active low: GPIO_PIN_RESET
 * switches the corresponding power MOSFET on.  Which output conducts depends
 * on the polarity of the half wave (level of the zero-cross input).
 *
 *  - Trailing edge (slot_mode 2): the output is switched on at the zero cross
 *    and off after slot_width us (dim_compare2/3).
 *  - Leading edge (slot_mode 1): both outputs stay off at the zero cross; the
 *    output is switched on after (slot_period - slot_width) us and off again
 *    at the next zero cross.
 *
 * Electrical protection behaviour of the original firmware that is preserved
 * here unchanged:
 *  - dimmer_set() limits the request to 980/1000, suppresses conduction
 *    windows shorter than 200 us and keeps at least 200 us before the end of
 *    the half wave.
 *  - qualified_edge() switches both outputs off when width or period is 0 and
 *    falls back to trailing edge for an unknown mode.
 *  - check_frequency() latches protection bit 0 after repeated deviations of
 *    the zero-cross rate from the detected mains frequency (> 20 %).
 *  - Over-current detection lives in adc_measurement.c (protection bit 4).
 *
 * This file is built with -ftrack-macro-expansion=0 (see calibration_map()).
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "dimmer.h"
#include "uart_protocol.h"

/* .bss, SRAM 0x20000390..0x20000553 (names sort in address order) */
CalibrationPoint calibration[102];          /**< host calibration table */
volatile MainsMeasurement mains_state;      /**< period measurement + active slot */
volatile uint8_t output_flag;               /**< cleared by stop_timing() */
volatile uint16_t protection_flags;         /**< bit 0 mains frequency, bit 4 over-current */
volatile uint8_t qualified_aux;             /**< cleared on every qualified edge */
volatile int32_t timing_lock;               /**< 1 while qualified_edge() copies cut_timing */
volatile int32_t zero_cross_fault_count;    /**< consecutive frequency deviations */

/* ---------------------------------------------------------------------------
 * Calibration
 *
 * The host may upload a 100-point curve (commands 0x30/0x31) into
 * calibration[2..101]: y is the requested brightness, x the phase-cut value.
 * ------------------------------------------------------------------------- */

/** Index i of the calibration segment [y(i+2), y(i+3)) that contains @p x, or -1. */
int calibration_interval(int16_t x)
{
    for (int i = 0; i < 99; i++) {
        if (x >= calibration[i + 2].y && x < calibration[i + 3].y) return i;
    }
    return -1;
}

/** Highest valid (1..1999) x value of the table, searching from the top; 0 if none. */
int calibration_max(void)
{
    for (int i = 99; i > 0; i--) {
        uint16_t x = calibration[i + 2].x;
        if ((uint16_t)(x - 1) <= 1998) return x;
    }
    return 0;
}

/**
 * Map a requested brightness through the calibration curve by linear
 * interpolation.  Without a complete table (last point 0) the request is
 * returned unchanged.
 *
 * The four table loads are written through LOADPTS on purpose: GCC -Og only
 * folds the "i + 2" index computation into the loads when they share one
 * source location, which in this build is achieved by the macro together with
 * -ftrack-macro-expansion=0 (the remaining documented flag assumption).
 */
int16_t calibration_map(int16_t request)
{
    if (request != 0 && calibration[101].x != 0 && calibration[101].y != 0) {
        if (request < calibration[3].y) request = calibration[3].y;
        int max = calibration_max();
        int i = calibration_interval(request);
        if (i == -1) return max;
#define LOADPTS(a, b, x, y, i) \
        uint16_t a = calibration[i + 2].x, b = calibration[i + 3].x, \
                 x = calibration[(unsigned)i + 2].y, y = calibration[(unsigned)i + 3].y
        LOADPTS(a, b, x, y, i);
        if ((y > 1000 && x > 1000) || (b > max && a > max)) return max;
        if (y > 1000) y = 1000;
        if (b > max) b = max;
        if (y == x) return a;
        float slope = (float)(b - a) / (float)(y - x);
        float offset = (float)(request - x) * slope;
        request = (int16_t)((float)(int)a + offset);
        if (request > max) request = max;
    }
    return request;
}

/* ---------------------------------------------------------------------------
 * Phase-cut timing
 * ------------------------------------------------------------------------- */

/**
 * Called from the TIM15 debounce sampler for every accepted zero cross.
 * @param level  zero-cross input level after the edge (selects the output)
 *
 * Copies the pending cut_timing into the active slot and arms TIM2 (PA12)
 * or TIM3 (PA11) for the end (trailing edge) or start (leading edge) of
 * conduction.  Also counts edges for the frequency supervision.
 */
void qualified_edge(int level)
{
    grid_edge_counting = 1;
    zero_cross_window.edges++;

    timing_lock = 1;
    mains_state.slot_mode = cut_timing.mode;
    mains_state.slot_width = cut_timing.width;
    mains_state.slot_period = cut_timing.period;
    timing_lock = 0;
    mains_state.slot_clear = 0;

    if (mains_state.slot_width == 0 || mains_state.slot_period == 0) {
        /* Off: both outputs inactive, no compare pending. */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
        HAL_TIM_OC_Stop_IT(&htim2, TIM_CHANNEL_1);
        HAL_TIM_OC_Stop_IT(&htim3, TIM_CHANNEL_1);
        return;
    }
    qualified_aux = 0;
    if (mains_state.slot_mode != 2 && mains_state.slot_mode != 1) mains_state.slot_mode = 2;

    if (mains_state.slot_mode == 2) {
        /* Trailing edge: conduct now, compare ends conduction after width. */
        if (level == 1) {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
            htim2.Instance->CCR1 = (uint16_t)mains_state.slot_width + htim2.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim2, TIM_CHANNEL_1);
        } else {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
            htim3.Instance->CCR1 = (uint16_t)mains_state.slot_width + htim3.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim3, TIM_CHANNEL_1);
        }
    } else if (mains_state.slot_mode == 1) {
        /* Leading edge: off now, compare starts conduction (period - width) later. */
        if (level == 1) {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
            htim2.Instance->CCR1 = (uint16_t)(mains_state.slot_period - mains_state.slot_width) + htim2.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim2, TIM_CHANNEL_1);
        } else {
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
            htim3.Instance->CCR1 = (uint16_t)(mains_state.slot_period - mains_state.slot_width) + htim3.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim3, TIM_CHANNEL_1);
        }
    }
}

/** TIM2 compare: end (trailing edge) or start (leading edge) of PA12 conduction. */
void dim_compare2(TIM_HandleTypeDef *h)
{
    (void)h;
    if (mains_state.slot_mode == 2) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
        HAL_TIM_OC_Stop_IT(&htim2, TIM_CHANNEL_1);
    } else if (mains_state.slot_mode == 1) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_RESET);
        HAL_TIM_OC_Stop_IT(&htim2, TIM_CHANNEL_1);
    }
}

/** TIM3 compare: end (trailing edge) or start (leading edge) of PA11 conduction. */
void dim_compare3(TIM_HandleTypeDef *h)
{
    (void)h;
    if (mains_state.slot_mode == 2) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
        HAL_TIM_OC_Stop_IT(&htim3, TIM_CHANNEL_1);
    } else if (mains_state.slot_mode == 1) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
        HAL_TIM_OC_Stop_IT(&htim3, TIM_CHANNEL_1);
    }
}

/** TIM16 compare.  TIM16 is never started by this firmware version. */
void stop_timing(TIM_HandleTypeDef *h)
{
    (void)h;
    HAL_TIM_OC_Stop_IT(&htim16, TIM_CHANNEL_1);
    output_flag = 0;
    output_flag = 0; /* the original stores twice */
}

/* ---------------------------------------------------------------------------
 * Mains frequency
 * ------------------------------------------------------------------------- */

/**
 * PB7 edge before the period is known: accumulate 8 TIM14 intervals (us),
 * then publish their average.  Original quirk: an interval spanning a
 * counter wrap is computed one tick short.
 */
void period_sample(void)
{
    uint16_t now = (uint16_t)htim14.Instance->CNT;
    if (mains_state.count >= 9) {
        mains_state.average = mains_state.sum >> 3;
    } else {
        mains_state.count++;
        if (mains_state.last != 0) {
            uint16_t dt;
            if (mains_state.last < now) {
                dt = now - mains_state.last;
            } else {
                dt = now - mains_state.last;
                dt--;
            }
            mains_state.sum += dt;
        }
        mains_state.last = now;
    }
}

/**
 * Wait up to 100 ms for the period measurement.  50 Hz is assumed unless a
 * measurement completed with an average of at most 8999 us between edges.
 */
void detect_mains_frequency(void)
{
    software_timer_start(&grid_timeout, 100);
    while (mains_state.average == 0 && !software_timer_ready(&grid_timeout))
        uart_dispatch();
    mains_state.frequency = 50;
    if (!software_timer_ready(&grid_timeout) && mains_state.average <= 8999)
        mains_state.frequency = 60;
}

/**
 * Every 4 s: compare the zero-cross rate of the last 2 s window with twice
 * the mains frequency.  More than 3 consecutive deviations above 20 % latch
 * protection bit 0 (reported to the host; cleared by the next command).
 */
void check_frequency(void)
{
    if (mains_state.frequency != 0) {
        int measured = grid_edge_count >> 1;
        int expected = (uint16_t)(mains_state.frequency << 1);
        int deviation = abs(measured - expected);
        int frequency = mains_state.frequency;
        int limit = frequency / 5;
        if (deviation > limit) {
            int count = zero_cross_fault_count;
            if (count < 100) {
                count++;
                zero_cross_fault_count = count;
                if (count > 3) {
                    zero_cross_fault_count = 0;
                    protection_flags |= 1;
                }
            }
        } else {
            zero_cross_fault_count = 0;
        }
    }
}

/* ---------------------------------------------------------------------------
 * Brightness
 * ------------------------------------------------------------------------- */

/**
 * Convert a brightness request (0..1000) into phase-cut timing for the next
 * half wave.
 * @param request  brightness in 1/1000
 * @param mode     1 = leading edge, 2 = trailing edge
 * @param bypass   non-zero skips the calibration curve
 */
void dimmer_set(int16_t request, int mode, int bypass)
{
    volatile PhaseCutTiming v;
    if (bypass == 0) request = calibration_map(request);
    if (request > 980) request = 980;
    v.period = mains_state.average <= 8999 ? 8333 : 10000;
    v.mode = mode;
    v.width = (uint32_t)(request * v.period) / 1000u;
    if (v.width < 200 || request == 0) v.width = 0;
    if (v.period - 199 <= v.width) v.width = v.period - 200;
    while (timing_lock == 1) {
    }
    cut_timing.mode = v.mode;
    cut_timing.width = v.width;
    cut_timing.period = v.period;
}

/** Reset a FadeContext (24 bytes). */
void fade_clear(void *p)
{
    memset(p, 0, 24);
}

/**
 * 20 ms fade step.  Adds step to the residual and applies whole units to the
 * current brightness until the target is within one step.
 */
void fade_update(void *context)
{
    FadeContext *f = context;
    double step = f->step;
    if (step == 0) return;
    int16_t target = f->target, current = f->current;
    double ad = __builtin_fabs((double)(target - current));
    if (__builtin_fabs(step) <= ad) {
        double r = f->residual;
        double v = step + r;
        f->residual = v;
        if (__builtin_fabs(v) >= 1) {
            int16_t n = (int16_t)v;
            current = current + n;
            f->current = current;
            f->residual = v - n;
            if (current < 0) f->current = 0;
            if (f->current > 1000) f->current = 1000;
            gate_level = f->current;
            dimmer_set(gate_level, drive_mode, 0);
        }
    } else {
        gate_level = target;
        fade_clear(f);
        dimmer_set(gate_level, drive_mode, 0);
    }
}

/**
 * 50 ms relative-dimming step (command 0x04): move gate_level by ramp_step
 * up or down, bounded by floor_level, gate_target and 10..1000.
 */
void relative_tick(void)
{
    if (fade_ramp_direction == 1) {
        gate_level = (uint16_t)gate_level + (uint16_t)ramp_step;
        if (floor_level != 0 && gate_level < (int)floor_level) gate_level = floor_level;
        if (gate_target != 0 && gate_level >= (int)gate_target) {
            gate_level = gate_target;
            fade_ramp_direction = 0;
        }
        if (gate_level > 1000) {
            gate_level = 1000;
            fade_ramp_direction = 0;
        }
        dimmer_set(gate_level, drive_mode, 0);
    } else if (fade_ramp_direction == 2) {
        gate_level = (uint16_t)gate_level - (uint16_t)ramp_step;
        if (floor_level != 0 && gate_level < (int)floor_level) gate_level = floor_level;
        if (gate_target != 0 && gate_level <= (int)gate_target) {
            gate_level = gate_target;
            fade_ramp_direction = 0;
        }
        if (gate_level < 10) {
            gate_level = 10;
            fade_ramp_direction = 0;
        }
        dimmer_set(gate_level, drive_mode, 0);
    }
}
