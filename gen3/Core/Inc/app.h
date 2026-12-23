/* app.h - interfaces between the application modules of the Gen3 dimmer coprocessor.
 *
 * Names are descriptive reconstructions; behaviour and calling conventions follow the
 * reference image.  Addresses in comments refer to the EU reference build. */
#ifndef APP_H
#define APP_H

#include <stdint.h>
#include <stdbool.h>
#include "stm32g0xx_hal.h"

/* First word of the persistent configuration block (flash page 0x0800f800). */
typedef union {
  uint32_t raw;
  struct {
    uint32_t mode : 8;    /* bit 0: phase mode select, bit 1: leading/trailing edge */
    uint32_t : 8;
    uint32_t param : 16;  /* host-settable parameter word */
  };
  struct {
    uint32_t : 17;
    uint32_t calib : 7;   /* bit 17: calibration done */
    uint32_t : 8;
  };
} config_flags_t;

typedef struct {
  config_flags_t flags;
  uint32_t word1;         /* bits 16..31: calibration value */
} config_header_t;

/* main.c */
void watchdog_fault(int fault);
void watchdog_init(IWDG_HandleTypeDef *hiwdg);
void watchdog_tick(uint32_t dt);
void supervision_tick(uint32_t dt);
void mode_apply(config_flags_t flags);
uint16_t config_get_param(void);
void config_set_param(uint16_t value);
void config_reapply_mode(void);
uint8_t overtemp_active(void);
bool protection_latched(void);
bool protection_active(void);
bool dimmer_test_active(void);
uint8_t sync_lost(void);
void pc15_pulse_start(void);
void sync_lost_clear(void);

/* config (group A) */
config_header_t config_get(void);
void config_set(config_header_t header);
void config_init(CRC_HandleTypeDef *hcrc);
void config_load_flags(void);
void calibration_init(int channel, uint32_t value, uint8_t enable);

/* dimmer control (group A) */
bool dimmer_mode_flag(int channel);
void dimmer_control_tick(void);
bool dimmer_is_on(int channel);
void dimmer_set_level(int channel, int level);
int dimmer_measure(void);
void dimmer_slow_tick(void);
bool dimmer_output_active(void);

/* ADC / mains measurement (adc.c) */
void adc_reset(int channel);
void adc_init(ADC_HandleTypeDef *hadc);
float adc_supply_peak(void);
int32_t adc_supply_rms(void);
void adc_process(void);
int32_t adc_current(int channel);
int32_t adc_power(int channel);
int32_t adc_ch7_avg(void);
float adc_vbat(void);
int32_t adc_ntc_raw(void);
void ntc_update(void);
float ntc_temperature(void);

/* phase control (group B) */
void phase_init(TIM_HandleTypeDef *htim_phase, TIM_HandleTypeDef *htim_free,
                COMP_HandleTypeDef *hcomp_a, COMP_HandleTypeDef *hcomp_b);
void phase_set_mode(int mode);
int32_t phase_position(void);
int32_t phase_period(void);
int phase_edge_trailing(void);
void phase_toggle_edge(void);
bool zero_cross_present(void);
void phase_poll(void);

/* UART (group C) */
void uart_cmd_init(UART_HandleTypeDef *huart);
void uart_debug_init(UART_HandleTypeDef *huart);
void uart_cmd_poll(void);
void debug_print(const char *fmt, ...);
void uart_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size);
void uart_tx_cplt_cb(UART_HandleTypeDef *huart);
void uart_error_cb(UART_HandleTypeDef *huart);
void uart_debug_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size);
void uart_debug_error_cb(UART_HandleTypeDef *huart);

#endif /* APP_H */
