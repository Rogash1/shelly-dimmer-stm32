/**
 * @file    soft_timer.c
 * @brief   Polled millisecond software timers.
 *
 * All timers count global_tick, which HAL_TIM_OC_DelayElapsedCallback()
 * increments once per millisecond from the TIM14 compare interrupt.  A timer
 * latches in SOFT_TIMER_EXPIRED until it is started or cleared again.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock Dimmer 1 STM32 firmware 2.58 (stm.bin
 * of the SHDM-1 v1.14.0 package), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#include "soft_timer.h"

/** Start (or restart) @p t with a timeout of @p interval milliseconds. */
void software_timer_start(volatile SoftwareTimer *t, uint16_t interval)
{
    t->start = global_tick;
    t->interval = interval;
    t->state = SOFT_TIMER_RUNNING;
}

/** Stop @p t; software_timer_ready() then reports 0 until it is restarted. */
void software_timer_clear(volatile SoftwareTimer *t)
{
    t->start = 0;
    t->interval = 0;
    t->state = SOFT_TIMER_STOPPED;
}

/**
 * Poll @p t.
 * @return 1 once the interval has elapsed (and on every later call until the
 *         timer is restarted or cleared), 0 while running or when stopped.
 *
 * Original quirk, preserved: when global_tick has wrapped since the start the
 * elapsed time is computed two ticks short.
 */
uint32_t software_timer_ready(volatile SoftwareTimer *t)
{
    if (t->state == SOFT_TIMER_EXPIRED) return 1;
    if (t->state != SOFT_TIMER_RUNNING) return 0;
    uint16_t elapsed = global_tick;
    if (t->start <= elapsed) {
        elapsed -= t->start;
    } else {
        elapsed -= t->start;
        elapsed -= 2;
    }
    if (elapsed >= t->interval) {
        t->state = SOFT_TIMER_EXPIRED;
        return 1;
    }
    return 0;
}
