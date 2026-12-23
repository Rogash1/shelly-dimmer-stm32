/**
 * @file    dimmer.h
 * @brief   Phase-cut control, calibration, mains supervision, fading (dimmer.c) and the shared dimmer state defined in main.c.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef DIMMER_H
#define DIMMER_H
#include <stdint.h>
#include "stm32f0xx_hal.h"

/* Mains period measurement plus the phase-cut slot that is active for the
 * current half wave (copied from cut_timing at every qualified zero cross). */
typedef struct {
    uint16_t last;          /* TIM14 count at the previous edge */
    uint16_t count;         /* number of measured periods (saturates at 9) */
    uint16_t average;       /* average period in TIM14 ticks (us), 0 = unknown */
    uint16_t reserved;
    uint32_t sum;           /* accumulated period samples */
    int16_t slot_period;    /* half-wave length in us (8333 or 10000) */
    int16_t slot_width;     /* conduction width in us */
    int16_t slot_mode;      /* 1 = leading edge, 2 = trailing edge */
    int16_t slot_reserved;
    uint32_t slot_clear;
    uint16_t frequency;     /* 50 or 60 Hz, 0 before detection */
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
extern volatile ZeroCrossInput active_input;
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
extern volatile MainsMeasurement mains_state;
extern volatile uint8_t output_flag;
extern volatile uint16_t protection_flags;
extern volatile uint8_t qualified_aux;
extern volatile int32_t timing_lock;
extern volatile int32_t zero_cross_fault_count;

int calibration_interval(int16_t x);
int calibration_max(void);
int16_t calibration_map(int16_t request);
void qualified_edge(int level);
void dim_compare2(TIM_HandleTypeDef *h);
void dim_compare3(TIM_HandleTypeDef *h);
void stop_timing(TIM_HandleTypeDef *h);
void period_sample(void);
void detect_mains_frequency(void);
void check_frequency(void);
void dimmer_set(int16_t request, int mode, int bypass);
void fade_clear(void *p);
void fade_update(void *context);
void relative_tick(void);

#endif
