/**
 * @file    uart_protocol.h
 * @brief   Host link: frame parser, commands and warmup (uart_protocol.c).
 *
 * ORIGIN: reverse-engineered.  Written by hand from disassembly and decompiler
 * output (Ghidra, REA) of Shelly's stock STM32 firmware 1.14.0
 * (stm_from_SHDM-2_v1.14.0.bin), without access to Shelly's source code, and
 * refined until it compiles to the identical image.  The program it reproduces
 * is copyrighted by Shelly / Allterco Robotics; no licence from the rights
 * holder is known (docs/LICENSE_ANALYSIS.md).  The GNU GPL version 3 of this
 * project applies only to this project's own contribution.
 */
#ifndef UART_PROTOCOL_H
#define UART_PROTOCOL_H
#include <stdint.h>
#include "soft_timer.h"

/* Receive state machine and transmit buffer of the host link. */
typedef struct {
    uint8_t state;          /* receive state 0..7 */
    uint8_t reserved[3];
    uint32_t pos;           /* bytes stored in frame[] */
    uint8_t byte;           /* last byte delivered by HAL_UART_Receive_IT */
    uint8_t remaining;      /* payload bytes still expected */
    uint8_t frame[250];     /* received frame */
    uint8_t tx[252];        /* outgoing frame */
} UartLink;

typedef struct { uint16_t brightness, time; } WarmupSettings;

extern volatile uint32_t poll_status;
extern uint16_t previous_request;
extern WarmupSettings settings_warmup;
extern volatile uint8_t uart_frame_ready;
extern volatile uint32_t uart_frame_timeout;
extern UartLink uart_link;
extern volatile uint8_t warmup_active;
extern volatile SoftwareTimer warmup_timer;
extern const uint8_t version_bytes[2];

uint16_t frame_checksum(const uint8_t *p, int n);
uint32_t warmup_start(int request, uint32_t duration);
void uart_send(uint8_t id, uint8_t cmd, const uint8_t *p, int n);
void command_switch(const uint8_t *p);
void command_switch_raw(const uint8_t *p);
void command_relative(const uint8_t *p);
void command_settings(const uint8_t *p);
void warmup_config(const uint8_t *p);
void command_poll(const uint8_t *p);
void command_fade(const uint8_t *p);
void command_input(const uint8_t *p);
void command_cal_clear(const uint8_t *p);
void uart_rx_reset(void);
void uart_rx_arm(void);
void uart_rx_byte(void);
void uart_dispatch(void);
void warmup_tick(void);

#endif
