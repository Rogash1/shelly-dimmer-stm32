/**
 * @file    stm32f0xx_hal_msp.c
 * @brief   MCU support package: peripheral clocks, pins, DMA and NVIC
 *          (STM32CubeMX structure).
 *
 * Written for this project (shelly-dimmer-stm32) following STM32CubeMX
 * conventions.  It contains no Shelly-specific application logic; see the
 * assessment in docs/LICENSE_ANALYSIS.md.  License: GNU GPL version 3, see
 * LICENSE.
 */
#include <stddef.h>
#include "main.h"

/* ABI checks for the handle layouts the original binary was built with. */
_Static_assert(offsetof(ADC_HandleTypeDef, DMA_Handle) == 0x30, "ADC handle layout");
_Static_assert(offsetof(DMA_HandleTypeDef, Parent) == 0x24, "DMA handle layout");
_Static_assert(sizeof(TIM_HandleTypeDef) == 0x40, "TIM handle layout");

void HAL_MspInit(void)
{
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
}

/** ADC1: PA5/PA7 analog, DMA1 channel 1 (peripheral to memory, halfwords). */
void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (hadc->Instance == ADC1) {
        __HAL_RCC_ADC1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        GPIO_InitStruct.Pin = GPIO_PIN_5 | GPIO_PIN_7;
        GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        hdma_adc.Instance = DMA1_Channel1;
        hdma_adc.Init.Direction = DMA_PERIPH_TO_MEMORY;
        hdma_adc.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_adc.Init.MemInc = DMA_MINC_ENABLE;
        hdma_adc.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
        hdma_adc.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
        hdma_adc.Init.Mode = DMA_NORMAL;
        hdma_adc.Init.Priority = DMA_PRIORITY_MEDIUM;
        if (HAL_DMA_Init(&hdma_adc) != HAL_OK) Error_Handler();
        __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc);
    }
}

/** Timer clocks and interrupt priorities (TIM15 debounce sampler highest). */
void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM1) {
        __HAL_RCC_TIM1_CLK_ENABLE();
    } else if (htim->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
        HAL_NVIC_SetPriority(TIM2_IRQn, 2, 0);
        HAL_NVIC_EnableIRQ(TIM2_IRQn);
    } else if (htim->Instance == TIM3) {
        __HAL_RCC_TIM3_CLK_ENABLE();
        HAL_NVIC_SetPriority(TIM3_IRQn, 2, 0);
        HAL_NVIC_EnableIRQ(TIM3_IRQn);
    } else if (htim->Instance == TIM14) {
        __HAL_RCC_TIM14_CLK_ENABLE();
        HAL_NVIC_SetPriority(TIM14_IRQn, 2, 0);
        HAL_NVIC_EnableIRQ(TIM14_IRQn);
    } else if (htim->Instance == TIM15) {
        __HAL_RCC_TIM15_CLK_ENABLE();
        HAL_NVIC_SetPriority(TIM15_IRQn, 1, 0);
        HAL_NVIC_EnableIRQ(TIM15_IRQn);
    } else if (htim->Instance == TIM16) {
        __HAL_RCC_TIM16_CLK_ENABLE();
        HAL_NVIC_SetPriority(TIM16_IRQn, 2, 0);
        HAL_NVIC_EnableIRQ(TIM16_IRQn);
    }
}

/** USART1: PA9 TX / PA10 RX, AF1. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (huart->Instance == USART1) {
        __HAL_RCC_USART1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        GPIO_InitStruct.Pin = GPIO_PIN_9 | GPIO_PIN_10;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF1_USART1;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
        HAL_NVIC_SetPriority(USART1_IRQn, 3, 0);
        HAL_NVIC_EnableIRQ(USART1_IRQn);
    }
}
