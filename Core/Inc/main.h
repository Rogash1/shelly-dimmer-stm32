/**
 * @file    main.h
 * @brief   PUBLIC PARTIAL SOURCE: peripheral handles and initialisation
 *          functions (see Core/Src/main.c).
 *
 * License: GNU GPL version 3, see LICENSE.
 */
#ifndef MAIN_H
#define MAIN_H
#include "stm32f0xx_hal.h"

extern ADC_HandleTypeDef hadc;
extern DMA_HandleTypeDef hdma_adc;
extern TIM_HandleTypeDef htim1, htim14, htim15, htim16, htim2, htim3;
extern UART_HandleTypeDef huart1;

GPIO_PinState read_pb7(void);
GPIO_PinState read_pb2(void);
void MX_GPIO_Init(void);
void MX_DMA_Init(void);
void MX_TIM1_Init(void);
void MX_TIM2_Init(void);
void MX_TIM3_Init(void);
void MX_TIM14_Init(void);
void MX_TIM16_Init(void);
void MX_TIM15_Init(void);
void MX_USART1_UART_Init(void);
void SystemClock_Config(void);
void Error_Handler(void);

#endif
