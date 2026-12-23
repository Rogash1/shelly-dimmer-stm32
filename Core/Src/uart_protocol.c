/**
 * @file    uart_protocol.c
 * @brief   Host (ESP8266) link of the stock firmware: frame reception,
 *          command dispatch, replies, and the warmup (start boost) feature.
 *
 * Frame format, both directions (USART1, 115200 8N1):
 *
 *   offset  0      1    2    3    4 .. 3+len   4+len   5+len   6+len
 *           0x01   id   cmd  len  payload      sum_hi  sum_lo  0x04
 *
 * sum is the 16-bit sum of the bytes id, cmd, len and payload.  A reply
 * echoes id and cmd.  Multi-byte payload fields are little endian.
 *
 * Commands handled by this firmware version (see uart_dispatch()):
 *   0x01  version            reply: 2 bytes {0x6f, 0x03}
 *   0x02  switch             int16 brightness (0..1000), calibrated; reply ack
 *   0x03  fade               int16 target, uint32 duration in ms; reply ack
 *   0x04  relative dimming   uint16 direction (1 up, 2 down), uint16 lower
 *                            limit, uint16 amount; reply {direction, level}
 *   0x05  switch raw         like 0x02 but without calibration and warmup
 *   0x10  poll               reply: 16 byte status, see command_poll()
 *   0x20  settings           level, mode, ramp step, threshold, warmup
 *   0x21  warmup             uint16 brightness, uint16 time in ms; reply ack
 *   0x30  calibration 1/2    50 (x, y) points -> calibration[2..51]; ack
 *   0x31  calibration 2/2    50 (x, y) points -> calibration[52..101]; ack
 *   0x35  calibration clear  reply ack
 *   0x40  measurement input  uint8 ADC input mode; reply ack
 * Unknown commands and frames with a bad checksum are ignored silently.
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

/* Receive states of uart_rx_byte(). */
#define RX_WAIT_START 0
#define RX_ID         1
#define RX_CMD        2
#define RX_LEN        3
#define RX_PAYLOAD    4
#define RX_SUM_HI     5
#define RX_SUM_LO     6
#define RX_END        7

#define FRAME_START   0x01
#define FRAME_END     0x04
#define RX_MAX_POS    246   /**< parser resets when more bytes were stored */

/* .bss, SRAM 0x20000554..0x20000771 (names sort in address order) */
volatile uint32_t poll_status;       /**< status word of the poll reply (never set) */
uint16_t previous_request;           /**< last applied level; 0 enables warmup */
WarmupSettings settings_warmup;      /**< warmup brightness and duration */
volatile uint8_t uart_frame_ready;   /**< complete frame waiting in uart_link */
volatile uint32_t uart_frame_timeout;/**< ms until an incomplete frame is dropped */
UartLink uart_link;                  /**< receive state and buffers */
volatile uint8_t warmup_active;      /**< warmup phase running */
volatile SoftwareTimer warmup_timer; /**< duration of the warmup phase */

/* .rodata */
const uint8_t version_bytes[2] = {0x6f, 0x03};

static inline uint16_t le16(const uint8_t *p)
{
    uint16_t v = p[0];
    v |= p[1] << 8;
    return v;
}

/** 16-bit byte sum used as frame checksum. */
uint16_t frame_checksum(const uint8_t *p, int n)
{
    uint16_t sum = 0;
    for (int i = 0; i < n; i++) sum += p[i];
    return sum;
}

/**
 * Warmup ("start boost"): when the light is switched on from off
 * (previous_request == 0) to a low level (1..100) and a warmup is
 * configured, drive the lamp at the warmup brightness for the warmup time
 * first.  warmup_tick() then continues to the requested level, either
 * directly or as a fade when @p duration > 100 ms.
 * @return 1 if the warmup phase was started.
 */
uint32_t warmup_start(int request, uint32_t duration)
{
    protection_flags = 0;
    if (settings_warmup.brightness != 0 && settings_warmup.time != 0 &&
        request > 0 && request <= 100 && previous_request == 0) {
        uint16_t mode = drive_mode;
        dimmer_set((int16_t)settings_warmup.brightness, mode, 0);
        software_timer_start(&warmup_timer, settings_warmup.time);
        if (duration < 101) {
            fade_clear(&fade_state);
            gate_level = request;
        } else {
            fade_state.current = settings_warmup.brightness;
            fade_state.target = request;
            fade_state.duration = duration;
            fade_state.residual = 0;
        }
        warmup_active = 1;
        previous_request = request;
        software_timer_start(&dim_supervision_timer, 4000);
        return 1;
    }
    warmup_active = 0;
    return 0;
}

/** Build and transmit a frame with @p n payload bytes (blocking, 20 ms timeout). */
void uart_send(uint8_t id, uint8_t cmd, const uint8_t *p, int n)
{
    int i;
    uart_link.tx[0] = FRAME_START;
    uart_link.tx[1] = id;
    uart_link.tx[2] = cmd;
    uart_link.tx[3] = n;
    if (p == NULL || n == 0) {
        i = 4;
    } else {
        memcpy(&uart_link.tx[4], p, n);
        i = n + 4;
    }
    uint16_t sum = frame_checksum(&uart_link.tx[1], n + 3);
    uart_link.tx[i++] = sum >> 8;
    uart_link.tx[i++] = sum;
    uart_link.tx[i++] = FRAME_END;
    HAL_UART_Transmit(&huart1, uart_link.tx, (uint16_t)i, 20);
}

/** 0x02: set brightness through the calibration curve (warmup aware). */
void command_switch(const uint8_t *p)
{
    uint8_t ack = 1;
    uart_send(p[1], p[2], &ack, 1);
    gate_level = *(const int16_t *)(p + 4);
    if (!warmup_active && !warmup_start(gate_level, 0)) {
        dimmer_set(gate_level, drive_mode, 0);
        protection_flags = 0;
        software_timer_start(&dim_supervision_timer, 4000);
        previous_request = gate_level;
    }
}

/** 0x05: set brightness without calibration curve and without warmup. */
void command_switch_raw(const uint8_t *p)
{
    uint8_t ack = 1;
    uart_send(p[1], p[2], &ack, 1);
    if (!warmup_active) {
        gate_level = *(const int16_t *)(p + 4);
        dimmer_set(gate_level, drive_mode, 1);
        protection_flags = 0;
        software_timer_start(&dim_supervision_timer, 4000);
        previous_request = gate_level;
    }
}

/**
 * 0x04: start relative dimming.  The target is the current level -/+
 * amount, bounded by the lower limit (down) or 1000 (up); relative_tick()
 * then moves by ramp_step every 50 ms.  Reply: {direction, level}.
 */
void command_relative(const uint8_t *p)
{
    uint16_t mode = le16(p + 4);
    fade_ramp_direction = mode;
    floor_level = le16(p + 6);
    if (mode == 2) {
        int16_t current = gate_level;
        uint16_t step = le16(p + 8);
        if (current - step < floor_level) gate_target = floor_level;
        else gate_target = current - step;
    } else if (mode == 1) {
        gate_target = le16(p + 8) + gate_level;
        if (gate_target > 1000) gate_target = 1000;
    }
    uint16_t answer[4];
    answer[0] = fade_ramp_direction;
    answer[1] = gate_level;
    uart_send(p[1], p[2], (const uint8_t *)answer, 4);
}

/**
 * 0x20 settings:
 *   [4]  int16  brightness        [6]  uint16 mode (1 leading, 2 trailing)
 *   [8]  uint16 ramp step 1..100  [10] uint16 zero-cross threshold x10 (50..150)
 *   [12] uint16 warmup brightness [14] uint16 warmup time (ms)
 * Out-of-range step / threshold values are ignored.  The ack is only sent
 * when the brightness is applied directly (not during or into warmup).
 */
void command_settings(const uint8_t *p)
{
    uint8_t ack = 1;
    int16_t request = le16(p + 4);
    gate_level = request;
    drive_mode = le16(p + 6);
    settings_warmup.brightness = le16(p + 12);
    settings_warmup.time = le16(p + 14);
    uint16_t threshold = le16(p + 10);
    uint16_t step = p[8];
    step |= p[9] << 8;
    uint16_t step_index = step - 1;
    if (step_index < 100) *(volatile uint16_t *)&ramp_step = step; /* raw halfword store, no sign conversion */
    if (threshold >= 50 && threshold <= 150) zero_cross_threshold = threshold / 10;
    if (!warmup_active && !warmup_start(request, 0)) {
        dimmer_set(gate_level, drive_mode, 0);
        uart_send(p[1], p[2], &ack, 1);
        previous_request = gate_level;
    }
}

/** 0x21: configure warmup brightness and time. */
void warmup_config(const uint8_t *p)
{
    uint8_t ack = 1;
    uint16_t value = p[4];
    value |= p[5] << 8;
    settings_warmup.brightness = value;
    value = p[6];
    value |= p[7] << 8;
    settings_warmup.time = value;
    uart_send(p[1], p[2], &ack, 1);
}

/**
 * 0x10 poll.  Reply payload (16 bytes, little endian):
 *   [0]  uint16 protection flags (bit 0 mains frequency, bit 4 over-current)
 *   [2]  int16  current brightness level
 *   [4]  uint16 measured value in mV (ADC input mode 3)
 *   [6]  uint32 smoothed power estimate (ADC input mode 4)
 *   [10] uint16 flags: bit 0 zero cross on PB2, bit 1 waveform shape
 *               detected, bit 4 leading edge active, bit 5 60 Hz mains,
 *               bit 15 start-up complete
 *   [12] uint32 poll_status (always 0 in this version)
 * The packed layout with the 32-bit field at offset 6 is what the original
 * code generation requires (GCC copies it halfword by halfword).
 */
void command_poll(const uint8_t *p)
{
    struct __attribute__((packed)) {
        uint16_t error, requested, adc0;
        uint32_t adc;
        uint16_t flags;
        uint32_t status;
        uint8_t reserved[16];
    } s;
    s.error = protection_flags;
    s.requested = gate_level;
    s.adc0 = measured_mv;
    s.adc = smoothed_power;
    s.flags = 0;
    s.status = poll_status;
    if (active_input.input_select == 1) s.flags = 1;
    if (firmware_ready) s.flags |= 0x8000;
    if (shape_detected) s.flags |= 2;
    if (mains_state.slot_mode == 1) s.flags |= 16;
    if (mains_state.frequency == 60) s.flags |= 32;
    uart_send(p[1], p[2], (const uint8_t *)&s, 16);
}

/**
 * 0x03: fade to int16 target over uint32 duration (ms) in 20 ms steps.
 * Durations up to 100 ms switch directly.  Ignored while warmup is active.
 */
void command_fade(const uint8_t *p)
{
    uint8_t ack = 1;
    uart_send(p[1], p[2], &ack, 1);
    if (warmup_active) return;
    protection_flags = 0;
    if (gate_level < 0) gate_level = 100;
    int16_t target = *(const int16_t *)(p + 4);
    uint32_t duration = *(const uint32_t *)(p + 6);
    if (warmup_start(target, duration)) return;
    if (duration > 100) {
        int16_t current = gate_level;
        fade_state.current = current;
        fade_state.target = target;
        fade_state.duration = duration;
        fade_state.residual = 0;
        fade_state.step = (double)(target - current) / (double)(duration / 20);
    } else {
        fade_clear(&fade_state);
        dimmer_set(target, drive_mode, 0);
        gate_level = target;
    }
    software_timer_start(&dim_supervision_timer, 4000);
    previous_request = target;
}

/** 0x40: select the ADC input / measurement mode (see adc_select_wait()). */
void command_input(const uint8_t *p)
{
    uint8_t ack = 1;
    uart_send(p[1], p[2], &ack, 1);
    uint8_t x = p[4];
    adc_input_pending = x;
    adc_select_wait(x);
    adc_set_state(1);
}

/** 0x35: erase the calibration table (falls back to the linear mapping). */
void command_cal_clear(const uint8_t *p)
{
    uint8_t ack = 1;
    uart_send(p[1], p[2], &ack, 1);
    memset((void *)calibration, 0, 408);
}

/** Discard any partial frame and wait for a new start byte. */
void uart_rx_reset(void)
{
    uart_link.state = RX_WAIT_START;
    uart_link.pos = 0;
    uart_frame_ready = 0;
}

/** Arm interrupt reception of the next byte into uart_link.byte. */
void uart_rx_arm(void)
{
    HAL_UART_Receive_IT(&huart1, &uart_link.byte, 1);
}

/**
 * Frame parser, called from the UART receive interrupt for every byte.
 * Bytes are ignored while a complete frame waits for uart_dispatch().
 * The start byte arms a 200 ms timeout (see HAL_TIM_OC_DelayElapsedCallback).
 * Original quirks, preserved: a zero-length payload is accepted, and the
 * first byte is stored after a volatile store of pos = 0.
 */
void uart_rx_byte(void)
{
    if (uart_frame_ready) return;
    if (uart_link.pos > RX_MAX_POS) uart_rx_reset();
    switch (uart_link.state) {
    case RX_WAIT_START:
        if (uart_link.byte == FRAME_START) {
            *(volatile uint32_t *)&uart_link.pos = 0;
            uart_link.frame[uart_link.pos++] = uart_link.byte;
            uart_frame_timeout = 200;
            uart_link.state = RX_ID;
        }
        break;
    case RX_ID:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        uart_link.state = RX_CMD;
        break;
    case RX_CMD:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        uart_link.state = RX_LEN;
        break;
    case RX_LEN:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        uart_link.remaining = uart_link.byte;
        if (uart_link.remaining != 0) uart_link.state = RX_PAYLOAD;
        else uart_link.state = RX_SUM_HI;
        break;
    case RX_PAYLOAD:
        if (uart_link.pos < 247) uart_link.frame[uart_link.pos++] = uart_link.byte;
        if (uart_link.remaining) uart_link.remaining--;
        if (!uart_link.remaining) uart_link.state = RX_SUM_HI;
        break;
    case RX_SUM_HI:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        uart_link.state = RX_SUM_LO;
        break;
    case RX_SUM_LO:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        uart_link.state = RX_END;
        break;
    case RX_END:
        uart_link.frame[uart_link.pos++] = uart_link.byte;
        if (uart_link.byte == FRAME_END) {
            uart_frame_timeout = 0;
            uart_frame_ready = 1;
        }
        break;
    default:
        break;
    }
}

/**
 * Execute a complete received frame (called from the main loop and from all
 * busy-wait loops).  Most commands cancel a running fade first.
 */
void uart_dispatch(void)
{
    typedef struct { uint8_t start, id, cmd, len, data[246]; } UartFrame;
    uint8_t ack = 1;
    if (!uart_frame_ready) return;
    const UartFrame *frame = (const UartFrame *)uart_link.frame;
    unsigned n = frame->len;
    uint16_t expected = frame->data[n] << 8;
    expected += frame->data[n + 1];
    if (frame_checksum(uart_link.frame + 1, n + 3) == expected) {
        switch (uart_link.frame[2]) {
        case 0x01:
            uart_send(uart_link.frame[1], uart_link.frame[2], version_bytes, 2);
            break;
        case 0x02:
            fade_clear(&fade_state);
            command_switch(uart_link.frame);
            break;
        case 0x05:
            fade_clear(&fade_state);
            command_switch_raw(uart_link.frame);
            break;
        case 0x04:
            fade_clear(&fade_state);
            command_relative(uart_link.frame);
            protection_flags = 0;
            software_timer_start(&dim_supervision_timer, 4000);
            break;
        case 0x20:
            fade_clear(&fade_state);
            command_settings(uart_link.frame);
            break;
        case 0x21:
            fade_clear(&fade_state);
            warmup_config(uart_link.frame);
            break;
        case 0x10:
            command_poll(uart_link.frame);
            break;
        case 0x03:
            fade_clear(&fade_state);
            command_fade(uart_link.frame);
            break;
        case 0x40:
            command_input(uart_link.frame);
            break;
        case 0x30:
            fade_clear(&fade_state);
            memcpy((void *)&calibration[2], uart_link.frame + 4, 200);
            uart_send(uart_link.frame[1], uart_link.frame[2], &ack, 1);
            break;
        case 0x31:
            fade_clear(&fade_state);
            memcpy((void *)&calibration[52], uart_link.frame + 4, 200);
            uart_send(uart_link.frame[1], uart_link.frame[2], &ack, 1);
            protection_flags = 0;
            software_timer_clear(&dim_supervision_timer);
            break;
        case 0x35:
            command_cal_clear(uart_link.frame);
            break;
        default:
            break;
        }
    }
    uart_rx_reset();
}

/**
 * End of the warmup phase: start the pending fade (when one was requested
 * with the warmup) or apply the requested level directly.
 */
void warmup_tick(void)
{
    if (software_timer_ready(&warmup_timer)) {
        software_timer_clear(&warmup_timer);
        warmup_active = 0;
        if (fade_state.target > 0)
            fade_state.step = (double)(fade_state.target - fade_state.current) /
                              (double)(fade_state.duration / 20u);
        else
            dimmer_set(gate_level, drive_mode, 0);
    }
}
