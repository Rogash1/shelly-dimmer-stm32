/**
 * @file    soft_timer.h
 * @brief   Polled millisecond software timers (see soft_timer.c).
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock Dimmer 1 STM32 firmware 2.58 (stm.bin
 * of the SHDM-1 v1.14.0 package), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef SOFT_TIMER_H
#define SOFT_TIMER_H

#include <stdint.h>

#define SOFT_TIMER_STOPPED 0u
#define SOFT_TIMER_RUNNING 1u
#define SOFT_TIMER_EXPIRED 2u

/** One software timer.  Instances are shared with interrupt context, hence
 *  the API takes volatile pointers. */
typedef struct {
    uint16_t interval; /**< timeout in ms */
    uint16_t start;    /**< global_tick value when started */
    uint16_t state;    /**< SOFT_TIMER_STOPPED / _RUNNING / _EXPIRED */
} SoftwareTimer;

/** 1 kHz tick, incremented by the TIM14 compare callback (defined in main.c). */
extern volatile uint16_t global_tick;

void software_timer_start(volatile SoftwareTimer *t, uint16_t interval);
void software_timer_clear(volatile SoftwareTimer *t);
uint32_t software_timer_ready(volatile SoftwareTimer *t);

#endif /* SOFT_TIMER_H */
