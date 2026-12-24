/**
 * @file    dimmer.c
 * @brief   Dimmer 1: calibration curve, zero-cross handling, phase-cut timing,
 *          mains frequency supervision, fades and relative dimming.
 *
 * Phase cut: at a qualified zero cross (PB2, sampled ten times) the pending
 * cut_timing becomes the active slot.  TIM16 switches PA11 and TIM1 marks the
 * next half wave, where TIM17 switches PA8; TIM3 ends the slot.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output of Shelly's stock STM32 firmware 2.58 (Dimmer 1), without access to
 * Shelly's source code.  The program it reproduces is copyrighted by Shelly /
 * Allterco Robotics; no licence from the rights holder is known
 * (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this project applies
 * only to this project's own contribution.
 */
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "dimmer.h"
#include "uart_protocol.h"

/* .bss, SRAM 0x200004bc..0x20000677 (names sort in address order) */
CalibrationPoint calibration[102];          /**< host calibration table */
MainsMeasurement mains_state;               /**< period measurement + active slot */
volatile uint8_t output_flag;               /**< 1 while a phase-cut slot runs */
volatile uint8_t protection_flags;          /**< 1: zero-cross rate off the mains frequency */
volatile int32_t timing_lock;               /**< dimmer_set() waits while it is 1 */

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

/**
 * Map a requested brightness through the calibration curve by linear
 * interpolation.  Without a complete table (last point 0) the request is
 * returned unchanged; outside the table the result is 1000.
 *
 * The four table loads are written through LOADPTS on purpose, as in the
 * Dimmer 2 (../Core/Src/dimmer.c): GCC -Og folds the "i + 2" index computation
 * into the loads in the original order only when they share one source
 * location, which the macro achieves together with -ftrack-macro-expansion=0
 * for this file (sources.sh).  Without the flag 4 bytes differ.
 */
int16_t calibration_map(int16_t request)
{
    if (request != 0 && calibration[101].x != 0 && calibration[101].y != 0) {
        if (request < calibration[3].y) request = calibration[3].y;
        int i = calibration_interval(request);
        if (i == -1) return 1000;
#define LOADPTS(a, b, x, y, i) \
        uint16_t a = calibration[i + 2].x, b = calibration[i + 3].x, \
                 x = calibration[(unsigned)i + 2].y, y = calibration[(unsigned)i + 3].y
        LOADPTS(a, b, x, y, i);
        if ((y > 1000 && x > 1000) || (b > 1000 && a > 1000)) return 1000;
        if (y > 1000) y = 1000;
        if (b > 1000) b = 1000;
        if (y == x) return a;
        float slope = (float)(b - a) / (float)(y - x);
        float offset = (float)(request - x) * slope;
        request = (int16_t)((float)(int)a + offset);
    }
    return request;
}

/* ---------------------------------------------------------------------------
 * Phase-cut timing
 * ------------------------------------------------------------------------- */

/** Sample PB2 ten times; a zero cross is accepted when more than 7 read high. */
uint8_t zero_cross_sample(void)
{
    int high = 0;
    for (int i = 0; i < 10; i++) {
        if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_2) == GPIO_PIN_SET) high++;
    }
    return high > 7;
}

/**
 * Zero cross on PB2 once the mains period is known.  Unless a slot is still
 * running, copy the pending cut_timing into the active slot, switch PA11
 * through TIM16 (end of conduction for trailing edge, start for leading
 * edge), arm TIM1 for the second half wave and TIM3 for the end of the slot.
 */
void zero_cross_edge(void)
{
    if (zero_cross_sample()) {
        grid_edge_counting = 1;
        zero_cross_window.edges++;
        if (output_flag == 0) {
            int16_t width, period;
            timing_lock = 1;
            mains_state.slot_mode = cut_timing.mode;
            mains_state.slot_width = width = cut_timing.width;
            mains_state.slot_period = period = cut_timing.period;
            timing_lock = 0;
            mains_state.slot_clear = 0;
            if (width == 0 || period == 0) {
                /* Off: both outputs inactive, no compare pending. */
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
                HAL_TIM_OC_Stop_IT(&htim16, TIM_CHANNEL_1);
                HAL_TIM_OC_Stop_IT(&htim17, TIM_CHANNEL_1);
                return;
            }
            if (mains_state.slot_mode == 1) {
                /* Leading edge: off now, TIM16 starts conduction (period - width) later. */
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
                htim16.Instance->CCR1 = (uint16_t)(mains_state.slot_period - mains_state.slot_width) + htim16.Instance->CNT - 1;
                HAL_TIM_OC_Start_IT(&htim16, TIM_CHANNEL_1);
            } else {
                /* Trailing edge: conduct now, TIM16 ends conduction after width. */
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
                HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
                htim16.Instance->CCR1 = (uint16_t)mains_state.slot_width + htim16.Instance->CNT - 1;
                HAL_TIM_OC_Start_IT(&htim16, TIM_CHANNEL_1);
            }
            htim1.Instance->CCR1 = (uint16_t)mains_state.slot_period + htim1.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim1, TIM_CHANNEL_1);
            htim3.Instance->CCR1 = (uint16_t)(2 * (mains_state.slot_period - 250)) + htim3.Instance->CNT - 1;
            HAL_TIM_OC_Start_IT(&htim3, TIM_CHANNEL_1);
            output_flag = 1;
        }
    }
}

/** TIM1 compare: second half wave, PA8 switched through TIM17. */
void dim_compare1(TIM_HandleTypeDef *h)
{
    (void)h;
    if (mains_state.slot_mode == 1) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
        htim17.Instance->CCR1 = (uint16_t)(mains_state.slot_period - mains_state.slot_width) + htim17.Instance->CNT - 1;
        HAL_TIM_OC_Start_IT(&htim17, TIM_CHANNEL_1);
    } else {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
        htim17.Instance->CCR1 = (uint16_t)mains_state.slot_width + htim17.Instance->CNT - 1;
        HAL_TIM_OC_Start_IT(&htim17, TIM_CHANNEL_1);
    }
    HAL_TIM_OC_Stop_IT(&htim1, TIM_CHANNEL_1);
}

/** TIM16 compare: start (leading edge) or end (trailing edge) of PA11 conduction. */
void dim_compare16(TIM_HandleTypeDef *h)
{
    (void)h;
    if (mains_state.slot_mode == 1)
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
    else
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_RESET);
    HAL_TIM_OC_Stop_IT(&htim16, TIM_CHANNEL_1);
}

/** TIM17 compare: start (leading edge) or end (trailing edge) of PA8 conduction. */
void dim_compare17(TIM_HandleTypeDef *h)
{
    (void)h;
    if (mains_state.slot_mode == 1)
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    else
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    HAL_TIM_OC_Stop_IT(&htim17, TIM_CHANNEL_1);
}

/** TIM3 compare: end of the slot, the next zero cross may start a new one. */
void dim_compare3(TIM_HandleTypeDef *h)
{
    (void)h;
    HAL_TIM_OC_Stop_IT(&htim3, TIM_CHANNEL_1);
    output_flag = 0;
}

/* ---------------------------------------------------------------------------
 * Mains frequency
 * ------------------------------------------------------------------------- */

/**
 * PB2 edge before the period is known (after start-up): accumulate 4 TIM14
 * intervals (us), then publish their average.
 */
void period_sample(void)
{
    if (gate_ready) {
        uint16_t now = (uint16_t)htim14.Instance->CNT;
        if (mains_state.count > 4) {
            mains_state.average = mains_state.sum >> 2;
        } else {
            mains_state.count++;
            if (mains_state.last != 0)
                mains_state.sum += (uint16_t)(now - mains_state.last);
            mains_state.last = now;
        }
    }
}

/** 60 Hz when the averaged edge interval is below 18000 us, else 50 Hz. */
void detect_mains_frequency(void)
{
    mains_state.frequency = 50;
    if (mains_state.average < 18000)
        mains_state.frequency = 60;
}

/**
 * Every 4 s: compare the zero-cross count of the last 2 s window with twice
 * the mains frequency; a deviation above 10 % sets protection_flags.
 */
void check_frequency(void)
{
    uint16_t count = grid_edge_count;
    int frequency = mains_state.frequency;
    if (frequency != 0 && count != 0) {
        int deviation = abs(count - (uint16_t)(frequency << 1));
        int limit = frequency / 10;
        if (deviation > limit) protection_flags = 1;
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
    int period = mains_state.average > 17999 ? 10000 : 8333;
    v.mode = mode;
    v.period = period;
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
