/* NTC temperature and UART handling (link group C).
 *
 * USART1 (115200 Bd) is the debug console: received data is discarded, the
 * transmit path sends queued chunks with HAL_UART_Transmit_IT.  debug_print()
 * is compiled out in this firmware, so nothing is ever queued.
 * USART2 (57600 Bd) carries the host protocol (stes.c): frames are received
 * with ReceiveToIdle (interrupt mode) and answered from uart_cmd_poll().
 */
#include "main.h"
#include "app.h"
#include <math.h>
#include <string.h>

#define NTC_VREF     3.0f      /* ADC reference */
#define NTC_FULL     4095.0f   /* 12-bit full scale */
#define NTC_R_SERIES 10000.0f  /* divider resistor */
#define NTC_R25      10000.0f  /* NTC at 25 C */
#define NTC_B        3950.0    /* B constant */
#define NTC_T25      298.15    /* 25 C in K */

/* .bss: the names keep the reference layout (variables are placed in name
 * order, see docs/LAYOUT.md). */
static volatile uint8_t dbg_done;     /* USART1 receive event */
static volatile int32_t dbg_inflight; /* bytes being transmitted */
static volatile int32_t dbg_next;             /* start of the queued data in txbuf_dbg */
static volatile int32_t dbg_offset;
static volatile int32_t dbg_pending;          /* queued bytes */
static volatile int32_t dbg_rx_len;
static UART_HandleTypeDef *huart_dbg;
static UART_HandleTypeDef *huart_host;
static volatile uint8_t rx_host_done; /* USART2 receive event */
static volatile int32_t rx_host_len;
static uint8_t rxbuf_dbg[64];
static uint8_t rxbuf_host[36];
static uint8_t txbuf_dbg[768];
static uint8_t txbuf_host[36];

static float ntc_kelvin(void)
{
  float v = (float)adc_ch7_avg() * NTC_VREF / NTC_FULL;
  float r = (v * NTC_R_SERIES) / (adc_vbat() - v);
  return NTC_B / (log(r / NTC_R25) + NTC_B / NTC_T25);
}

float ntc_temperature(void)
{
  return ntc_kelvin() - 273.15;
}

bool uart_tx_idle(void)
{
  return dbg_inflight == 0;
}

void uart_debug_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size)
{
  if (huart == huart_dbg)
  {
    dbg_rx_len = size;
    dbg_done = 1;
  }
}

void uart_debug_tx_cplt_cb(UART_HandleTypeDef *huart)
{
  if (huart == huart_dbg)
  {
    if (dbg_pending)
    {
      dbg_offset += dbg_inflight;
      HAL_UART_Transmit_IT(huart, txbuf_dbg + dbg_next, dbg_pending);
      dbg_inflight = dbg_pending;
      dbg_pending = 0;
    }
    else
    {
      dbg_inflight = 0;
      dbg_offset = 0;
    }
  }
}

void uart_debug_error_cb(UART_HandleTypeDef *huart)
{
  if (huart == huart_dbg)
  {
    dbg_rx_len = 0;
    dbg_done = 1;
  }
}

void uart_cmd_rx_event_cb(UART_HandleTypeDef *huart, uint16_t size)
{
  if (huart == huart_host)
  {
    rx_host_len = size;
    rx_host_done = 1;
  }
}

void uart_cmd_error_cb(UART_HandleTypeDef *huart)
{
  if (huart == huart_host)
  {
    rx_host_len = 0;
    rx_host_done = 1;
  }
}

void debug_print(const char *fmt, ...)
{
  (void)fmt;
}

void uart_cmd_poll(void)
{
  HAL_NVIC_DisableIRQ(USART1_IRQn);
  if (dbg_done)
  {
    dbg_rx_len = 0;
    dbg_done = 0;
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    if (HAL_UARTEx_ReceiveToIdle_IT(huart_dbg, rxbuf_dbg, sizeof(rxbuf_dbg)) != HAL_OK)
    {
      HAL_UART_AbortReceive_IT(huart_dbg);
      if (HAL_UARTEx_ReceiveToIdle_IT(huart_dbg, rxbuf_dbg, sizeof(rxbuf_dbg)) != HAL_OK)
        while (1)
          ;
    }
  }
  HAL_NVIC_EnableIRQ(USART1_IRQn);

  HAL_NVIC_DisableIRQ(USART2_IRQn);
  if (rx_host_done)
  {
    int32_t len = rx_host_len;
    rx_host_len = 0;
    rx_host_done = 0;
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    if (len != 0)
    {
      uint16_t tx_len = 0;
      memset(txbuf_host, 0, sizeof(txbuf_host));
      proto_rx(rxbuf_host, (uint16_t)len, txbuf_host, &tx_len);
      HAL_UART_Transmit_IT(huart_host, txbuf_host, tx_len);
    }
    if (HAL_UARTEx_ReceiveToIdle_IT(huart_host, rxbuf_host, sizeof(rxbuf_host)) != HAL_OK)
    {
      HAL_UART_AbortReceive_IT(huart_host);
      if (HAL_UARTEx_ReceiveToIdle_IT(huart_host, rxbuf_host, sizeof(rxbuf_host)) != HAL_OK)
        while (1)
          ;
    }
  }
  HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void uart_debug_init(UART_HandleTypeDef *huart)
{
  huart_dbg = huart;
  if (HAL_UARTEx_ReceiveToIdle_IT(huart, rxbuf_dbg, sizeof(rxbuf_dbg)) != HAL_OK)
  {
    HAL_UART_AbortReceive_IT(huart_dbg);
    if (HAL_UARTEx_ReceiveToIdle_IT(huart_dbg, rxbuf_dbg, sizeof(rxbuf_dbg)) != HAL_OK)
      while (1)
        ;
  }
}

void uart_cmd_init(UART_HandleTypeDef *huart)
{
  huart_host = huart;
  /* The reference starts the first host reception in the console buffer
   * (with the host frame size); later receptions use rxbuf_host. */
  HAL_UARTEx_ReceiveToIdle_IT(huart, rxbuf_dbg, sizeof(rxbuf_host));
  proto_enable();
}
