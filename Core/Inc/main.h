/**
 * @file    main.h
 * @brief   Peripheral handles, main.c state and board helpers.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef MAIN_H
#define MAIN_H
#include "stm32f0xx_hal.h"
#include "soft_timer.h"

extern ADC_HandleTypeDef hadc;
extern DMA_HandleTypeDef hdma_adc;
extern TIM_HandleTypeDef htim1, htim14, htim15, htim16, htim2, htim3;
extern UART_HandleTypeDef huart1;

extern volatile SoftwareTimer dim_ramp_timer, dim_step_timer, dim_supervision_timer, grid_timeout;
extern volatile uint8_t firmware_ready, uart_reset_requested;
extern volatile int32_t zero_cross_low, zero_cross_total, zero_cross_up;
extern GPIO_PinState (*volatile zero_cross_read)(void);
extern volatile uint16_t zero_cross_threshold;

GPIO_PinState read_pb7(void);
GPIO_PinState read_pb2(void);
void delay_service(uint16_t ticks);
void SystemClock_Config(void);
void Error_Handler(void);

#endif
