/**
 * @file    adc_measurement.h
 * @brief   ADC capture, calibration and load supervision (adc_measurement.c).
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef ADC_MEASUREMENT_H
#define ADC_MEASUREMENT_H
#include <stdint.h>
#include "soft_timer.h"

typedef struct { double sum; uint16_t count; } WeightedAccumulator;

extern uint16_t adc_buffer[1000];
extern int16_t adc_calibration;
extern volatile uint8_t adc_capture_request;
extern volatile uint16_t adc_counter;
extern volatile uint32_t adc_input_mode;
extern volatile uint8_t adc_input_pending;
extern volatile uint8_t adc_ready;
extern volatile uint8_t adc_running;
extern volatile uint32_t adc_state;
extern volatile SoftwareTimer adc_timeout;
extern uint8_t adc_window_count;
extern uint16_t measured_mv;
extern float offset_voltage;
extern uint16_t quiescent_level;
extern uint8_t shape_detected;
extern uint32_t smoothed_power;
extern uint8_t spike_count;
extern uint8_t waveform_hits;
extern WeightedAccumulator weighted_accum;
extern double *volatile weights;
extern float mains_voltage;

uint16_t adc_mean(void);
float adc_scaled_mean(void);
uint16_t adc_max(void);
uint16_t adc_half_mean(int offset);
void adc_accumulate(double v);
uint32_t adc_shape(int16_t begin, int16_t end, uint16_t offset, uint16_t threshold, int unused);
void adc_shape_tick(void);
uint16_t adc_peak_deviation(void);
void adc_peak_tick(void);
double adc_weighted_sum(void);
void adc_process(void);
uint32_t adc_select(uint32_t channel);
uint32_t adc_unselect(uint32_t channel);
void adc_dma_start(void);
void adc_dma_stop(void);
void adc_select_wait(uint32_t mode);
void adc_set_state(uint32_t s);
uint8_t adc_get_state(void);
void adc_edge(int p);
void adc_poll(void);
uint32_t adc_wait(uint16_t ticks);
void adc_initial_cal3(void);
void adc_initial_cal2(void);
void adc_initial_cal1(void);
void adc_make_weights(void);

#endif
