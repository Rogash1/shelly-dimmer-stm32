/**
 * @file    main.h
 * @brief   Dimmer 1: peripheral handles and globals shared with main.c.
 */
#ifndef MAIN_H
#define MAIN_H

#include "stm32f0xx_hal.h"
#include "soft_timer.h"

extern TIM_HandleTypeDef htim1, htim14, htim16, htim17, htim2, htim3;
extern UART_HandleTypeDef huart1;
extern volatile SoftwareTimer dim_ramp_timer, dim_step_timer, dim_supervision_timer, pulse_timeout;
extern volatile uint8_t gate_ready, uart_reset_requested;
extern volatile uint32_t gate_power_acc, gate_power_capture, gate_power_period;

void mains_init(void);
void SystemClock_Config(void);

#endif
