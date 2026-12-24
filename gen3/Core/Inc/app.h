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
    uint32_t calib : 7;   /* bit 17: calibration required */
    uint32_t : 8;
  };
  struct {
    uint32_t mode_ok : 1;
    uint32_t trailing : 1;
    uint32_t mode_b2 : 1;
    uint32_t : 14;
    uint32_t uncalibrated : 1;
    uint32_t grid_220v : 1;
    uint32_t : 13;
  };
} config_flags_t;

typedef union {
  uint32_t raw;
  struct {
    uint32_t lo : 16;
    uint32_t max_level : 16;  /* calibrated maximum level */
  };
} config_word1_t;

/* Interface calibration points (config block offset 8). */
typedef struct {
  int32_t pt[11];
  int32_t min;
  int32_t max;
} calib_points_t;

/* Configuration header: one flash double-word. */
typedef union {
  uint64_t dw;
  struct {
    config_flags_t flags;
    config_word1_t word1;
  };
} config_header_t;

/* Hardware variant (STES-EU vs STES-US power stage), see docs/VARIANTS.md. */
#ifdef STES_VARIANT_US
#define STES_FW_MAJOR       60      /* 0x30 version reply byte 1 */
#define STES_NTC_LIMIT      796
#define STES_NTC_OFFSET     795.1456310679612
#define STES_RAMP_MIN_MS    12
#define STES_ZC_DELAY_LO    34
#define STES_ZC_DELAY_LN    136
#define STES_DEFAULT_MODE   1       /* leading edge */
#define STES_VMON_SCALE     103.0f  /* supply monitor divider */
#define STES_TEMP_TRIP      113.0f  /* overtemperature trip, deg C */
#define STES_TEMP_RESUME    107.0f
#define STES_TIM_PRESCALER  266     /* TIM2/TIM3 phase timer prescaler */
#define STES_SQRT2          1.414214f
#define STES_POWER_DIV      160     /* power = mean * Vrms / div */
#define STES_CURRENT_MUL    279     /* current = mean * mul / 100 */
#else
#define STES_FW_MAJOR       0
#define STES_NTC_LIMIT      490
#define STES_NTC_OFFSET     489.68609865470853
#define STES_RAMP_MIN_MS    1
#define STES_ZC_DELAY_LO    40
#define STES_ZC_DELAY_LN    110
#define STES_DEFAULT_MODE   7       /* trailing edge */
#define STES_VMON_SCALE     223.0f  /* supply monitor divider */
#define STES_TEMP_TRIP      103.0f  /* overtemperature trip, deg C */
#define STES_TEMP_RESUME    97.0f
#define STES_TIM_PRESCALER  319     /* TIM2/TIM3 phase timer prescaler */
#define STES_SQRT2          1.4142135f
#define STES_POWER_DIV      235     /* power = mean * Vrms / div */
#define STES_CURRENT_MUL    235     /* current = mean * mul / 100 */
#endif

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
int config_set(config_header_t header);
void config_init(CRC_HandleTypeDef *hcrc);
void config_defaults(void);
void config_load_flags(void);
void calibration_init(int channel, uint16_t value, uint8_t enable);

/* calibration state machine (dimmer.c) */
void dimmer_calibrate(int channel, uint32_t mode);
uint8_t dimmer_needs_calibration(int channel);
bool dimmer_mode_flag(int channel);
void dimmer_control_tick(void);
bool dimmer_level_fault(int channel);
bool dimmer_sync_fault(int channel);

/* output control (output.c) */
calib_points_t *config_points(int channel);
uint8_t dimmer_is_on(int channel);
int dimmer_set_level(int channel, int level);
void dimmer_set_ramp(int channel, int ms);
void dimmer_set_gamma(int channel, float gamma);
int dimmer_command(int channel, int level);
int dimmer_measure();  /* (int channel); called without argument in main.c */
int dimmer_probe_level(int channel);
int dimmer_get_level(int channel);
uint8_t dimmer_busy(int channel);
int dimmer_output_active(void);
void dimmer_slow_tick(void);

/* host protocol (stes.c) */
void stes_set_ramp(int channel, int ms);
void stes_set_gamma(int channel, int gamma50);
int stes_set_level(int channel, int level);
int stes_fault(void);
uint16_t stes_get_param(void);
void stes_set_param(uint16_t value);
uint8_t stes_overtemp(void);
uint8_t stes_overload(void);
bool stes_protection(void);
bool stes_sync_error(void);
uint8_t stes_level_fault(int channel);
void stes_reset_faults(void);
void stes_status(uint8_t *buf, uint8_t code, uint8_t channel, int value);
void proto_reset(void);
void proto_rx(const uint8_t *data, uint32_t len, uint8_t *tx, uint16_t *tx_len);
void proto_enable(void);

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
void phase_monitor(void);
float ntc_temperature(void);

/* phase control (group B) */
void phase_init(TIM_HandleTypeDef *htim_phase, TIM_HandleTypeDef *htim_free,
                COMP_HandleTypeDef *hcomp_a, COMP_HandleTypeDef *hcomp_b);
void phase_set_mode(int m);
int32_t phase_position(void);
int32_t phase_period(void);
void phase_request(int32_t level);
void phase_set_level(int channel, int value);
const char *phase_mode_name(void);
int phase_get_level(int channel);
int phase_max_delay(void);
void phase_overload_clear(void);
uint8_t phase_overload(void);
bool phase_ready(void);
int phase_edge_trailing(void);
void phase_toggle_edge(void);
bool zero_cross_present(void);
void phase_poll(void);

/* UART (group C) */
void uart_debug_init(UART_HandleTypeDef *huart);
void uart_cmd_init(UART_HandleTypeDef *huart);
void uart_cmd_poll(void);
bool uart_tx_idle(void);
void debug_print(const char *fmt, ...);
void uart_debug_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size);
void uart_debug_tx_cplt_cb(UART_HandleTypeDef *huart);
void uart_debug_error_cb(UART_HandleTypeDef *huart);
void uart_cmd_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size);
void uart_cmd_error_cb(UART_HandleTypeDef *huart);

#endif /* APP_H */
