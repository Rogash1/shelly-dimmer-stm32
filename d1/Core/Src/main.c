/**
 * @file    main.c
 * @brief   Shelly Dimmer 1 STM32F031 co-processor: peripheral setup, interrupt
 *          callbacks and the cooperative main loop.
 *
 * Reconstructed from the stock coprocessor firmware 2.58 shipped in the
 * SHDM-1 package v1.14.0 (stm.bin, sha256 b0cb3aae...9c42).  The program is an
 * earlier version of the Dimmer 2 firmware (see ../Core for that one).
 *
 * Hardware (as configured below):
 *  - PB2        zero-cross input (EXTI, rising edge)
 *  - PA8/PA11   gate outputs of the two power switches (active high)
 *  - TIM2 CH2   input capture of the metering IC pulse output (power)
 *  - USART1     115200 8N1 link to the ESP8266 host (PA9/PA10)
 *  - TIM14      1 kHz system tick (global_tick) via compare interrupt
 *  - TIM3/TIM16/TIM17  phase-cut compare timers
 *  - TIM1       second half wave of a phase-cut slot (dim_compare1)
 *
 * NOTE: global variable names are chosen so that they sort, per object file,
 * in the original SRAM address order (GCC emits -fdata-sections objects
 * sorted by name).  Do not rename them without re-checking the layout.
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output of Shelly's stock STM32 firmware, without access to Shelly's source
 * code.  The program it reproduces is copyrighted by Shelly / Allterco
 * Robotics; no licence from the rights holder is known
 * (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this project applies
 * only to this project's own contribution.
 */
#include <string.h>
#include "main.h"
#include "dimmer.h"
#include "uart_protocol.h"

/* .data */
/** Brightness change per relative-dimming step (command 0x20 may change it). */
volatile int16_t ramp_step = 5;

/* .bss, SRAM 0x20000030..0x20000297 */
volatile PhaseCutTiming cut_timing;          /**< timing for the next half wave */
volatile SoftwareTimer dim_ramp_timer;       /**< 50 ms relative-dimming tick */
volatile SoftwareTimer dim_step_timer;       /**< 20 ms fade tick, 500 ms start-up wait */
volatile SoftwareTimer dim_supervision_timer;/**< 4 s mains frequency check */
uint16_t drive_mode;                         /**< 1 = leading, 2 = trailing edge */
volatile uint16_t fade_ramp_direction;       /**< relative dimming: 0 off, 1 up, 2 down */
FadeContext fade_state;                      /**< active fade (command 0x03) */
volatile uint16_t floor_level;               /**< relative dimming lower limit */
int16_t gate_level;                          /**< current brightness 0..1000 */
volatile uint32_t gate_power_acc;            /**< cleared with the pulse period, never read */
volatile uint32_t gate_power_capture;        /**< TIM2 capture of the previous pulse */
volatile uint32_t gate_power_period;         /**< TIM2 ticks between two metering pulses */
volatile uint8_t gate_ready;                 /**< set when start-up completed */
volatile uint16_t gate_target;               /**< relative dimming end level */
volatile uint16_t global_tick;               /**< 1 kHz tick */
volatile uint16_t grid_edge_count;           /**< qualified edges in last 2 s window */
volatile uint8_t grid_edge_counting;         /**< 2 s edge counting window active */
TIM_HandleTypeDef htim1;
TIM_HandleTypeDef htim14;
TIM_HandleTypeDef htim16;
TIM_HandleTypeDef htim17;
TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;
UART_HandleTypeDef huart1;
volatile SoftwareTimer pulse_timeout;        /**< 3 s without metering pulse: power 0 */
volatile uint8_t uart_reset_requested;       /**< receive timeout: reset parser */
struct ZeroCrossWindow zero_cross_window;    /**< 2 s window: ms ticks / edges */

/* ---------------------------------------------------------------------------
 * Peripheral initialisation (STM32CubeMX style)
 * ------------------------------------------------------------------------- */

void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* Both gate outputs start inactive (low). */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8 | GPIO_PIN_11, GPIO_PIN_RESET);

    /* Zero-cross input. */
    GPIO_InitStruct.Pin = GPIO_PIN_2;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* Gate outputs. */
    GPIO_InitStruct.Pin = GPIO_PIN_8 | GPIO_PIN_11;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    HAL_NVIC_SetPriority(EXTI2_3_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(EXTI2_3_IRQn);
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

/** TIM3: 1 MHz free-running phase-cut compare timer. */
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

/** TIM2: 1 MHz 32-bit counter, CH2 captures the metering IC pulse output. */
void MX_TIM2_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_IC_InitTypeDef sConfigIC = {0};

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 47;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 0xffffffffu;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim2);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig);
    HAL_TIM_IC_Init(&htim2);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig);
    sConfigIC.ICPolarity = TIM_INPUTCHANNELPOLARITY_RISING;
    sConfigIC.ICSelection = TIM_ICSELECTION_DIRECTTI;
    sConfigIC.ICPrescaler = TIM_ICPSC_DIV1;
    sConfigIC.ICFilter = 0;
    HAL_TIM_IC_ConfigChannel(&htim2, &sConfigIC, TIM_CHANNEL_2);
    HAL_TIM_IC_Start(&htim2, TIM_CHANNEL_2);
    __HAL_TIM_ENABLE_IT(&htim2, TIM_IT_CC2);
    __HAL_TIM_ENABLE(&htim2);
}

/** TIM17: phase-cut compare timer. */
void MX_TIM17_Init(void)
{
    TIM_OC_InitTypeDef sConfigOC = {0};
    TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

    htim17.Instance = TIM17;
    htim17.Init.Prescaler = 47;
    htim17.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim17.Init.Period = 0xffff;
    htim17.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim17.Init.RepetitionCounter = 0;
    htim17.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim17);
    HAL_TIM_OC_Init(&htim17);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 5000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
    sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    HAL_TIM_OC_ConfigChannel(&htim17, &sConfigOC, TIM_CHANNEL_1);
    sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
    sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
    sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
    sBreakDeadTimeConfig.DeadTime = 0;
    sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
    sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
    sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
    HAL_TIMEx_ConfigBreakDeadTime(&htim17, &sBreakDeadTimeConfig);
}

/** TIM16: phase-cut compare timer. */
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
    sConfigOC.Pulse = 5000;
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

/** TIM1: compare timer for the second half wave (dim_compare1). */
void MX_TIM1_Init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};
    TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

    htim1.Instance = TIM1;
    htim1.Init.Prescaler = 47;
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = 0xffff;
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.RepetitionCounter = 0;
    htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    HAL_TIM_Base_Init(&htim1);
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig);
    HAL_TIM_OC_Init(&htim1);
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig);
    sConfigOC.OCMode = TIM_OCMODE_TIMING;
    sConfigOC.Pulse = 10000;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
    sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    HAL_TIM_OC_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1);
    sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
    sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
    sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
    sBreakDeadTimeConfig.DeadTime = 0;
    sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
    sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
    sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
    HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig);
}

/* ---------------------------------------------------------------------------
 * HAL callbacks
 * ------------------------------------------------------------------------- */

/**
 * Zero-cross edge on PB2.  Until the mains period is known every edge feeds
 * period_sample(); afterwards zero_cross_edge() starts the half wave.
 */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == GPIO_PIN_2) {
        if (mains_state.average != 0)
            zero_cross_edge();
        else
            period_sample();
    }
}

/**
 * Output-compare events of all timers.
 *  - TIM14: 1 kHz tick, 2 s zero-cross edge counting window, UART receive
 *           timeout (requests a parser reset when it reaches 1).
 *  - TIM1, TIM3, TIM16, TIM17: phase-cut compare events (dimmer.c).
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
    if (h == &htim1) dim_compare1(h);
    if (h == &htim3) dim_compare3(h);
    if (h == &htim16) dim_compare16(h);
    if (h == &htim17) dim_compare17(h);
}

/** Metering pulse captured on TIM2 CH2: store the period between two pulses. */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h)
{
    if (h == &htim2) {
        uint32_t capture = HAL_TIM_ReadCapturedValue(h, TIM_CHANNEL_2);
        if (gate_power_capture != 0)
            gate_power_period = gate_power_capture < capture ? capture - gate_power_capture
                                                             : capture - gate_power_capture;
        gate_power_capture = capture;
        software_timer_start(&pulse_timeout, 3000);
    }
}

/** One byte received: feed the frame parser and re-arm reception. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
    (void)h;
    uart_rx_byte();
    uart_rx_arm();
}

/** Initial value of the mains measurement (before any zero cross). */
void mains_init(void)
{
    mains_state.slot_clear = 10;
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
 * Start-up: clocks and peripherals, UART reception armed, 100 ms settle.
 * Then up to 500 ms (serving host frames) until the mains period is known,
 * mains frequency detection, dimmer off, and the periodic timers.
 */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    mains_init();
    MX_GPIO_Init();
    MX_USART1_UART_Init();
    MX_TIM14_Init();
    MX_TIM2_Init();
    MX_TIM17_Init();
    MX_TIM16_Init();
    MX_TIM1_Init();
    MX_TIM3_Init();
    uart_rx_arm();
    HAL_Delay(100);
    gate_ready = 1;
    software_timer_start(&dim_step_timer, 500);
    for (;;) {
        if (mains_state.average != 0) break;
        if (software_timer_ready(&dim_step_timer)) break;
        uart_dispatch();
    }
    detect_mains_frequency();
    dimmer_set(0, 0, 1);
    software_timer_start(&pulse_timeout, 3000);
    software_timer_start(&dim_step_timer, 20);
    software_timer_start(&dim_supervision_timer, 4000);
    software_timer_start(&dim_ramp_timer, 50);

    for (;;) {
        uart_dispatch();
        if (uart_reset_requested) {
            uart_reset_requested = 0;
            uart_rx_reset();
        }
        if (software_timer_ready(&dim_step_timer)) {
            software_timer_start(&dim_step_timer, 20);
            fade_update(&fade_state);
        }
        if (software_timer_ready(&pulse_timeout)) {
            gate_power_period = 0;
            gate_power_acc = 0;
        }
        if (software_timer_ready(&dim_supervision_timer)) {
            software_timer_clear(&dim_supervision_timer);
            check_frequency();
        }
        if (software_timer_ready(&dim_ramp_timer)) {
            software_timer_start(&dim_ramp_timer, 50);
            relative_tick();
        }
        warmup_tick();
    }
}
