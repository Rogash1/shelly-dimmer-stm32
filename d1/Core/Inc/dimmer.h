/**
 * @file    dimmer.h
 * @brief   Phase-cut control, calibration, mains supervision, fading (dimmer.c) and the shared dimmer state defined in main.c.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock Dimmer 1 STM32 firmware 2.58 (stm.bin
 * of the SHDM-1 v1.14.0 package), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef DIMMER_H
#define DIMMER_H
#include <stdint.h>
#include "stm32f0xx_hal.h"

#ifndef MM_V_AVG
#define MM_V_AVG volatile
#define MM_V_PER
#define MM_V_WID volatile
#define MM_V_MODE volatile
#define MM_V_CLR volatile
#define MM_V_FREQ
#endif

/* Mains period measurement plus the phase-cut slot that is active for the
 * current half wave (copied from cut_timing at every qualified zero cross). */
typedef struct {
    uint16_t last;          /* TIM14 count at the previous edge */
    uint16_t count;         /* number of measured intervals (saturates at 5) */
    MM_V_AVG uint16_t average; /* average interval in TIM14 ticks (us), 0 = unknown */
    uint16_t reserved;
    uint32_t sum;           /* accumulated interval samples */
    MM_V_PER int16_t slot_period; /* half-wave length in us (8333 or 10000) */
    MM_V_WID int16_t slot_width;  /* conduction width in us */
    MM_V_MODE int16_t slot_mode;  /* 1 = leading edge, 2 = trailing edge */
    int16_t slot_reserved;
    MM_V_CLR uint32_t slot_clear;
    MM_V_FREQ uint16_t frequency; /* 50 or 60 Hz, 0 before detection */
} MainsMeasurement;

/* Phase-cut timing requested by dimmer_set(); applied at the next zero cross. */
typedef struct { int16_t mode, period, width; } PhaseCutTiming;

/* Linear fade from current to target in 20 ms steps. */
typedef struct {
    int16_t current, target;
    uint32_t duration;      /* ms */
    double step, residual;
} FadeContext;

/* Host supplied brightness calibration: entries 2..101 hold (x, y) pairs. */
typedef struct { uint16_t x, y; } CalibrationPoint;

/* Zero-cross input selection, written by the auto detection in adc_initial_cal3(). */
typedef struct { uint8_t reserved, input_select; } ZeroCrossInput;

/* main.c */
extern volatile PhaseCutTiming cut_timing;
extern uint16_t drive_mode;
extern volatile uint16_t fade_ramp_direction, floor_level, gate_target;
extern FadeContext fade_state;
extern int16_t gate_level;
extern volatile uint16_t grid_edge_count;
extern volatile uint8_t grid_edge_counting;
extern volatile int16_t ramp_step;
extern struct ZeroCrossWindow { uint16_t ticks, edges; } zero_cross_window;

/* dimmer.c */
extern CalibrationPoint calibration[102];
extern MainsMeasurement mains_state;
extern volatile uint8_t output_flag;
extern volatile uint8_t protection_flags;
extern volatile int32_t timing_lock;

int calibration_interval(int16_t x);
int16_t calibration_map(int16_t request);
uint8_t zero_cross_sample(void);
void zero_cross_edge(void);
void dim_compare1(TIM_HandleTypeDef *h);
void dim_compare3(TIM_HandleTypeDef *h);
void dim_compare16(TIM_HandleTypeDef *h);
void dim_compare17(TIM_HandleTypeDef *h);
void period_sample(void);
void detect_mains_frequency(void);
void check_frequency(void);
void dimmer_set(int16_t request, int mode, int bypass);
void fade_clear(void *p);
void fade_update(void *context);
void relative_tick(void);

#endif
