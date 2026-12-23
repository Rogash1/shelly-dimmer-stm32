/**
 * @file    main.c
 * @brief   Shelly Dimmer 2 STM32F051 co-processor: peripheral setup, interrupt
 *          callbacks and the cooperative main loop.
 *
 * Reconstructed from stock firmware v1.14.0 (stm_from_SHDM-2_v1.14.0.bin).
 * The build reproduces that image byte for byte; see docs/RECONSTRUCTION.md.
 *
 * Hardware overview (as configured below):
 *  - PB7 / PB2  zero-cross inputs (EXTI, both edges); one is selected at start
 *  - PA11/PA12  gate outputs of the two power switches (active low)
 *  - PA5 / PA7  ADC inputs (load current / mains voltage measurement)
 *  - USART1     115200 8N1 link to the ESP8266 host (PA9/PA10)
 *  - TIM14      1 kHz system tick (global_tick) via compare interrupt
 *  - TIM15      zero-cross debounce sampler (10 us)
 *  - TIM2/TIM3  phase-cut compare timers for PA12 / PA11
 *  - TIM16      auxiliary one-shot (stop_timing)
 *
 * NOTE: global variable names in this project are chosen so that they sort,
 * per object file, in the original SRAM address order.  GCC emits
 * -fdata-sections objects sorted by section name, so the names determine the
 * RAM layout.  Do not rename them without re-checking the layout.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#include <string.h>
#include "main.h"
#include "dimmer.h"
#include "uart_protocol.h"
#include "adc_measurement.h"

/* ---------------------------------------------------------------------------
 * Initialised data (.data, SRAM 0x20000008..0x20000013)
 * ------------------------------------------------------------------------- */

/** Brightness change per relative-dimming step (command 0x20 may change it). */
volatile int16_t ramp_step = 5;
/** Reads the selected zero-cross input; switched to read_pb2 by auto detection. */
GPIO_PinState (*volatile zero_cross_read)(void) = read_pb7;
/** Debounce: equal TIM15 samples needed to accept a zero-cross edge. */
volatile uint16_t zero_cross_threshold = 10;

/* ---------------------------------------------------------------------------
 * Zero-initialised data (.bss, SRAM 0x200000a0..0x2000038f)
 * ------------------------------------------------------------------------- */

volatile ZeroCrossInput active_input;        /**< selected zero-cross input */
volatile PhaseCutTiming cut_timing;          /**< timing for the next half wave */
volatile SoftwareTimer dim_ramp_timer;       /**< 50 ms relative-dimming tick */
volatile SoftwareTimer dim_step_timer;       /**< 20 ms fade tick */
volatile SoftwareTimer dim_supervision_timer;/**< 4 s mains frequency check */
uint16_t drive_mode;                         /**< 1 = leading, 2 = trailing edge */
volatile uint16_t fade_ramp_direction;       /**< relative dimming: 0 off, 1 up, 2 down */
FadeContext fade_state;                      /**< active fade (command 0x03) */
volatile uint8_t firmware_ready;             /**< set when start-up completed */
volatile uint16_t floor_level;               /**< relative dimming lower limit */
int16_t gate_level;                          /**< current brightness 0..1000 */
volatile uint16_t gate_target;               /**< relative dimming end level */
volatile uint16_t global_tick;               /**< 1 kHz tick */
volatile uint16_t grid_edge_count;           /**< qualified edges in last 2 s window */
volatile uint8_t grid_edge_counting;         /**< 2 s edge counting window active */
volatile SoftwareTimer grid_timeout;         /**< delay_service() / detection timer */
ADC_HandleTypeDef hadc;
DMA_HandleTypeDef hdma_adc;
TIM_HandleTypeDef htim1;
TIM_HandleTypeDef htim14;
TIM_HandleTypeDef htim15;
TIM_HandleTypeDef htim16;
TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;
UART_HandleTypeDef huart1;
volatile uint8_t uart_reset_requested;       /**< receive timeout: reset parser */
volatile int32_t zero_cross_low;             /**< debounce samples read low */
volatile int32_t zero_cross_total;           /**< debounce samples taken */
volatile int32_t zero_cross_up;              /**< debounce samples read high */
struct ZeroCrossWindow zero_cross_window;    /**< 2 s window: ms ticks / edges */

/* ---------------------------------------------------------------------------
 * GPIO helpers
 * ------------------------------------------------------------------------- */

GPIO_PinState read_pb7(void)
{
    return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_7);
}

GPIO_PinState read_pb2(void)
{
    return HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_2);
}

/* ---------------------------------------------------------------------------
 * Peripheral initialisation (STM32CubeMX style)
 * ------------------------------------------------------------------------- */

void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* Both gate outputs start inactive (high). */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11 | GPIO_PIN_12, GPIO_PIN_SET);

    /* Zero-cross inputs. */
    GPIO_InitStruct.Pin = GPIO_PIN_2 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* Gate outputs. */
    GPIO_InitStruct.Pin = GPIO_PIN_11 | GPIO_PIN_12;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    HAL_NVIC_SetPriority(EXTI2_3_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI2_3_IRQn);
    HAL_NVIC_SetPriority(EXTI4_15_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI4_15_IRQn);
}

void MX_DMA_Init(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();
    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
}

void MX_ADC_Init(void)
{
    ADC_ChannelConfTypeDef sConfig = {0};

    hadc.Instance = ADC1;
    hadc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    hadc.Init.Resolution = ADC_RESOLUTION_12B;
    hadc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc.Init.ScanConvMode = ADC_SCAN_DIRECTION_FORWARD;
    hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    hadc.Init.LowPowerAutoWait = DISABLE;
    hadc.Init.LowPowerAutoPowerOff = DISABLE;
    hadc.Init.ContinuousConvMode = ENABLE;
    hadc.Init.DiscontinuousConvMode = DISABLE;
    hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc.Init.DMAContinuousRequests = DISABLE;
    hadc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    HAL_ADC_Init(&hadc);

    sConfig.Channel = ADC_CHANNEL_5;
    sConfig.Rank = ADC_RANK_CHANNEL_NUMBER;
    sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
    HAL_ADC_ConfigChannel(&hadc, &sConfig);
    sConfig.Channel = ADC_CHANNEL_7;
    HAL_ADC_ConfigChannel(&hadc, &sConfig);

    /* The calibration factor left in DR is kept as a signed sample offset. */
    HAL_ADCEx_Calibration_Start(&hadc);
    adc_calibration = (int16_t)HAL_ADC_GetValue(&hadc);
}

void MX_TIM1_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};

    htim1.Instance = TIM1;
    htim1.Init.Prescaler = 0;
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = 2400;
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.RepetitionCounter = 0;
    htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim1);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig);
}

/** TIM2: 1 MHz free-running compare timer for the PA12 phase cut. */
void MX_TIM2_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 47;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 0xffffffffu;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim2);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig);
    HAL_TIM_OC_Init(&htim2);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 5000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_OC_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1);
}

/** TIM3: 1 MHz free-running compare timer for the PA11 phase cut. */
void MX_TIM3_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};

    htim3.Instance = TIM3;
    htim3.Init.Prescaler = 47;
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3.Init.Period = 0xffffu;
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim3);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig);
    HAL_TIM_OC_Init(&htim3);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 5000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_OC_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1);
}

/** TIM14: 1 MHz, compare interrupt re-armed every 1000 us -> 1 kHz tick. */
void MX_TIM14_Init(void)
{
    TIM_OC_InitTypeDef sConfigOC = {0};

    htim14.Instance = TIM14;
    htim14.Init.Prescaler = 47;
    htim14.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim14.Init.Period = 0xffffu;
    htim14.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim14.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim14);
    HAL_TIM_OC_Init(&htim14);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 1000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_OC_ConfigChannel(&htim14, &sConfigOC, TIM_CHANNEL_1);
    __HAL_TIM_ENABLE_IT(&htim14, TIM_IT_CC1);
    __HAL_TIM_ENABLE(&htim14);
}

void MX_TIM16_Init(void)
{
    TIM_OC_InitTypeDef sConfigOC = {0};
    TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

    htim16.Instance = TIM16;
    htim16.Init.Prescaler = 47;
    htim16.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim16.Init.Period = 0xffff;
    htim16.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim16.Init.RepetitionCounter = 0;
    htim16.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim16);
    HAL_TIM_OC_Init(&htim16);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 10000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
    sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    HAL_TIM_OC_ConfigChannel(&htim16, &sConfigOC, TIM_CHANNEL_1);
    sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
    sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
    sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
    sBreakDeadTimeConfig.DeadTime = 0;
    sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
    sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
    sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
    HAL_TIMEx_ConfigBreakDeadTime(&htim16, &sBreakDeadTimeConfig);
}

/** TIM15: zero-cross debounce sampler, compare every 10 us after an edge. */
void MX_TIM15_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};
    TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

    htim15.Instance = TIM15;
    htim15.Init.Prescaler = 47;
    htim15.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim15.Init.Period = 0xffff;
    htim15.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim15.Init.RepetitionCounter = 0;
    htim15.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim15);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim15, &sClockSourceConfig);
    HAL_TIM_OC_Init(&htim15);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim15, &sMasterConfig);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 10;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
    sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    HAL_TIM_OC_ConfigChannel(&htim15, &sConfigOC, TIM_CHANNEL_1);
    sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
    sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
    sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
    sBreakDeadTimeConfig.DeadTime = 0;
    sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
    sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
    sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
    HAL_TIMEx_ConfigBreakDeadTime(&htim15, &sBreakDeadTimeConfig);
}

void MX_USART1_UART_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    HAL_UART_Init(&huart1);
    HAL_NVIC_SetPriority(USART1_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

/* ---------------------------------------------------------------------------
 * HAL callbacks
 * ------------------------------------------------------------------------- */

/**
 * Zero-cross edge on PB7 or PB2.  Until the mains period is known every PB7
 * edge feeds period_sample().  Afterwards an edge on the selected input
 * starts the TIM15 debounce sampler (first sample 9 us later).
 */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    switch (pin) {
    case GPIO_PIN_7:
        if (mains_state.average == 0)
            period_sample();
        else if (active_input.input_select == 0) {
            htim15.Instance->CCR1 = htim15.Instance->CNT + 9;
            HAL_TIM_OC_Start_IT(&htim15, TIM_CHANNEL_1);
            zero_cross_total = 0;
            zero_cross_low = 0;
            zero_cross_up = 0;
        }
        break;
    case GPIO_PIN_2:
        if (active_input.input_select == 1) {
            htim15.Instance->CCR1 = htim15.Instance->CNT + 9;
            HAL_TIM_OC_Start_IT(&htim15, TIM_CHANNEL_1);
            zero_cross_total = 0;
            zero_cross_low = 0;
            zero_cross_up = 0;
        }
        break;
    }
}

/**
 * Output-compare events of all timers.
 *  - TIM14: 1 kHz tick, 2 s zero-cross edge counting window, UART receive
 *           timeout (requests a parser reset when it reaches 1).
 *  - TIM2/TIM3: end of the phase-cut delay for PA12 / PA11.
 *  - TIM16: stop_timing().
 *  - TIM15: debounce sampler.  The edge is accepted once
 *           zero_cross_threshold samples agree; the level gives the polarity.
 */
void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h)
{
    if (h == &htim14) {
        h->Instance->CCR1 = (uint16_t)h->Instance->CNT + 999;
        global_tick++;
        if (grid_edge_counting && ++zero_cross_window.ticks >= 2000) {
            grid_edge_count = zero_cross_window.edges;
            zero_cross_window.ticks = 0;
            zero_cross_window.edges = 0;
            grid_edge_counting = 0;
        }
        if (uart_frame_timeout) {
            uart_frame_timeout--;
            if (uart_frame_timeout == 1) uart_reset_requested = 1;
        }
    }
    if (h == &htim2) dim_compare2(h);
    if (h == &htim3) dim_compare3(h);
    if (h == &htim16) stop_timing(h);
    if (h == &htim15) {
        htim15.Instance->CCR1 = htim15.Instance->CNT + 9;
        GPIO_PinState (*read_pin)(void) = zero_cross_read;
        if (read_pin) {
            if (read_pin() == 1) zero_cross_up++;
            else zero_cross_low++;
        }
        zero_cross_total++;
        if (zero_cross_up >= zero_cross_threshold) {
            HAL_TIM_OC_Stop_IT(&htim15, TIM_CHANNEL_1);
            adc_edge(1);
            qualified_edge(1);
        } else if (zero_cross_low >= zero_cross_threshold) {
            HAL_TIM_OC_Stop_IT(&htim15, TIM_CHANNEL_1);
            adc_edge(0);
            qualified_edge(0);
        } else {
            /* The original re-reads both volatiles here without using them. */
            (void)zero_cross_threshold;
            (void)zero_cross_total;
        }
    }
}

/** One byte received: feed the frame parser and re-arm reception. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
    (void)h;
    uart_rx_byte();
    uart_rx_arm();
}

/** ADC DMA buffer full: stop the conversion and flag the buffer as ready. */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h)
{
    (void)h;
    adc_dma_stop();
}

/** Busy-wait @p ticks ms while still serving host frames. */
void delay_service(uint16_t ticks)
{
    software_timer_start(&grid_timeout, ticks);
    while (!software_timer_ready(&grid_timeout))
        uart_dispatch();
}

/** 48 MHz system clock: HSI/2 x 12 PLL; USART1 clocked from PCLK1. */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct;
    RCC_ClkInitTypeDef RCC_ClkInitStruct;
    RCC_PeriphCLKInitTypeDef PeriphClkInit;

    memset(&RCC_OscInitStruct, 0, sizeof RCC_OscInitStruct);
    memset(&RCC_ClkInitStruct, 0, sizeof RCC_ClkInitStruct);
    memset(&PeriphClkInit, 0, sizeof PeriphClkInit);

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL12;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1);

    PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART1;
    PeriphClkInit.Usart1ClockSelection = RCC_USART1CLKSOURCE_PCLK1;
    HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit);
}

/* ---------------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------------- */

/**
 * Start-up sequence:
 *  1. clocks and peripherals, UART reception armed, both gates off
 *  2. 500 ms settle, mains frequency detection (50/60 Hz)
 *  3. dimmer off, ADC offset / mains voltage / zero-cross input calibration
 *  4. start the fade (20 ms), relative-dimming (50 ms) and supervision (4 s)
 *     timers, prepare the sine weights and start current measurement
 * Then a cooperative loop serves the host link and the periodic tasks.
 */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    __HAL_RCC_DMA1_CLK_ENABLE();
    MX_GPIO_Init();
    MX_DMA_Init();
    MX_ADC_Init();
    MX_TIM1_Init();
    MX_TIM2_Init();
    MX_TIM3_Init();
    MX_TIM14_Init();
    MX_TIM16_Init();
    MX_USART1_UART_Init();
    MX_TIM15_Init();
    uart_rx_arm();
    uart_rx_reset();
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, GPIO_PIN_SET);
    delay_service(500);
    detect_mains_frequency();
    dimmer_set(0, 0, 1);
    adc_initial_cal1();
    adc_initial_cal2();
    adc_initial_cal3();
    software_timer_start(&dim_step_timer, 20);
    software_timer_start(&dim_ramp_timer, 50);
    software_timer_start(&dim_supervision_timer, 4000);
    adc_make_weights();
    adc_select_wait(4);
    adc_set_state(1);
    zero_cross_read = active_input.input_select == 0 ? read_pb7 : read_pb2;
    firmware_ready = 1;

    for (;;) {
        uart_dispatch();
        if (uart_reset_requested) {
            uart_reset_requested = 0;
            uart_rx_reset();
        }
        adc_poll();
        if (software_timer_ready(&dim_step_timer)) {
            software_timer_start(&dim_step_timer, 20);
            fade_update(&fade_state);
        }
        if (software_timer_ready(&dim_supervision_timer)) {
            software_timer_clear(&dim_supervision_timer);
            if (grid_edge_count != 0) check_frequency();
        }
        if (software_timer_ready(&dim_ramp_timer)) {
            software_timer_start(&dim_ramp_timer, 50);
            relative_tick();
        }
        warmup_tick();
    }
}

/** Called by HAL error paths; the original firmware ignores errors. */
void Error_Handler(void)
{
}
