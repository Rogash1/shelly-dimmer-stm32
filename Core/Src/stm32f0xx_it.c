/**
 * @file    stm32f0xx_it.c
 * @brief   Cortex-M0 exception and peripheral interrupt handlers
 *          (STM32CubeMX structure).
 *
 * Written for this project (shelly-dimmer-stm32) following STM32CubeMX
 * conventions.  It contains no Shelly-specific application logic; see the
 * assessment in docs/LICENSE_ANALYSIS.md.  License: GNU GPL version 3, see
 * LICENSE.
 */
#include "main.h"

void NMI_Handler(void)
{
}

void HardFault_Handler(void)
{
    while (1) {
    }
}

void SVC_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}

/** PB2 zero-cross input. */
void EXTI2_3_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_2);
}

/** PB7 zero-cross input. */
void EXTI4_15_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_7);
}

void DMA1_Channel1_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc);
}

void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim2);
}

void TIM3_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim3);
}

void TIM14_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim14);
}

void TIM15_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim15);
}

void TIM16_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim16);
}

void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart1);
}
