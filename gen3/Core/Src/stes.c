/*
 * stes.c - host (ESP) command protocol (Gen3 LPSU, image 0x5194-0x5534)
 *
 * Reconstructed from the reference image; see analysis/LAYOUT.md for
 * provenance.  Frames: 0xAA 0x55 <len> <cmd> <payload...> <checksum>,
 * checksum = two's complement of the sum of <len> and the payload bytes.
 * Replies echo the header with bit 7 set in <cmd>.
 */
#include <string.h>
#include "main.h"
#include "app.h"

#define PROTO_MAX_RX   36
#define PROTO_MAX_TX   35

typedef struct {
  int32_t count;      /* 0x00 */
  uint8_t state;      /* 0x04 */
  uint8_t buf[18];    /* 0x05: AA 55 len cmd payload..., checksum at [17] */
  int32_t timeout;    /* 0x18 */
} proto_rx_t;

static volatile uint8_t proto_blocked = 1;
static proto_rx_t rx;

/* ---- status and protocol -------------------------------------------- */

void stes_status(uint8_t *buf, uint8_t code, uint8_t channel, int value)
{
  int8_t st;
  int level;

  buf[0] = code;
  buf[1] = channel;
  buf[2] = stes_fault() << 1 | dimmer_is_on(0);
  st = stes_overload() << 2 | stes_protection() << 1;
  st |= stes_overtemp();
  st |= dimmer_needs_calibration(channel) << 3;
  st |= dimmer_mode_flag(channel) << 4;
  st |= stes_sync_error() << 5;
  st |= stes_level_fault(channel) << 6;
  buf[4] = value >> 8;
  buf[5] = value;
  buf[3] = st;
  level = dimmer_get_level(channel);
  buf[6] = level >> 8;
  buf[7] = level;
}

/* ---- protocol ------------------------------------------------------- */

void proto_reset(void)
{
  rx.count = 0;
  rx.state = 0;
  memset(rx.buf, 0, sizeof(rx.buf));
}

static uint8_t proto_checksum(const uint8_t *data, uint32_t len)
{
  uint8_t sum = len - 1;

  while (len--)
    sum += data[len];
  return ~sum;
}

void proto_rx(const uint8_t *data, uint32_t len, uint8_t *tx, uint16_t *tx_len)
{
  const uint8_t *p, *end;
  uint8_t c, cs, cmd, ch;
  uint8_t *out;
  uint16_t n;
  int a, b, v;
  uint16_t u;

  if (len > PROTO_MAX_RX)
    return;
  *tx_len = 0;
  for (p = data, end = data + len; p != end; p++) {
    if (proto_blocked)
      continue;
    c = *p;
    switch (rx.state) {
    case 0:
      if (rx.count == 0) {
        if (c != 0xAA)
          break;
      } else if (rx.count == 1) {
        if (c != 0x55) {
          proto_reset();
          break;
        }
      } else if (rx.count == 2) {
        if (c < 1 || c > 14) {
          if (c == 0xAA)
            rx.count = 1;
          else
            proto_reset();
        } else {
          rx.buf[2] = c;
          rx.state = 1;
          rx.count = 0;
          rx.timeout = 200;
        }
        break;
      }
      rx.buf[rx.count++] = c;
      break;

    case 1:
      rx.buf[3 + rx.count++] = c;
      if (rx.count == rx.buf[2])
        rx.state = 2;
      break;

    case 2:
      cs = proto_checksum(&rx.buf[3], rx.buf[2]);
      rx.buf[17] = c;
      if (c != cs) {
        proto_reset();
        debug_print("CRC:%02X\r\n", cs);
        break;
      }
      if (rx.buf[3] > 0x7f) {
        proto_reset();
        break;
      }
      out = tx + *tx_len;
      memmove(out, rx.buf, 4);
      switch (rx.buf[3]) {
      case 0x30:
        ch = rx.buf[4];
        out[4] = 0;
        out[5] = STES_FW_MAJOR;
        out[6] = 20;
        debug_print("STES: Read version, HW Rev. %d\r\n", ch);
        n = 3;
        break;
      case 0x40:
        ch = rx.buf[4];
        a = rx.buf[5] != 0;
        out[4] = 17;
        debug_print("STES: WR vport wrong param\r\n");
        out[5] = ch;
        out[6] = a;
        n = 3;
        break;
      case 0x41:
        ch = rx.buf[4];
        out[4] = 17;
        out[6] = 0;
        debug_print("STES: RD vport wrong param\r\n");
        out[5] = ch;
        n = 3;
        break;
      case 0x50:
        out[5] = rx.buf[4];
        out[4] = 17;
        out[6] = 0;
        debug_print("STES: SET lRL wrong param\r\n");
        n = 3;
        break;
      case 0x51:
        ch = rx.buf[4];
        out[4] = 17;
        debug_print("STES: RSET lRL wrong param\r\n");
        out[5] = ch;
        out[6] = 0;
        n = 3;
        break;
      case 0x52:
        ch = rx.buf[4];
        out[4] = 17;
        out[6] = 0;
        debug_print("STES: RD lRL wrong param\r\n");
        out[5] = ch;
        n = 3;
        break;
      case 0x60:
        ch = rx.buf[4];
        stes_status(out + 4, 0, ch, dimmer_measure(ch));
        n = 8;
        break;
      case 0x62:
        stes_reset_faults();
        /* fall through */
      case 0x61:
        v = (rx.buf[5] << 8) + rx.buf[6];
        ch = rx.buf[4];
        stes_set_ramp(ch, (rx.buf[7] << 8) + rx.buf[8]);
        stes_set_gamma(ch, rx.buf[9]);
        a = stes_set_level(ch, v) ? 0 : 18;
        stes_status(out + 4, a, ch, v);
        n = 8;
        break;
      case 0x63:
        out[4] = 0;
        u = stes_get_param();
        out[5] = u >> 8;
        out[6] = u;
        n = 3;
        break;
      case 0x64:
        out[4] = 0;
        v = (uint16_t)__REV16(rx.buf[4] | rx.buf[5] << 8);
        stes_set_param(v);
        out[5] = v >> 8;
        out[6] = v;
        n = 3;
        break;
      case 0x65:
        ch = rx.buf[4];
        out[5] = ch;
        if (ch != 0) {
          out[4] = 17;
          a = b = v = 0xffff;
        } else {
          a = adc_power(0);
          b = adc_supply_rms();
          v = adc_current(0);
          out[4] = ch;
        }
        out[6] = a >> 8;
        out[7] = a;
        out[8] = b >> 8;
        out[9] = b;
        out[10] = v >> 8;
        out[11] = v;
        n = 8;
        break;
      case 0x66:
        out[4] = 0;
        ch = rx.buf[4];
        out[5] = ch;
        a = rx.buf[5];
        stes_set_level(ch, 0);
        dimmer_calibrate(ch, a);
        n = 2;
        break;
      default:
        out[4] = 16;
        n = 1;
        break;
      }
      out[3] |= 0x80;
      out[2] = ++n;                                 /* payload length */
      n += 4;                                       /* whole frame incl. checksum */
      out[n - 1] = proto_checksum(&out[3], n - 4);
      v = *tx_len + n;
      if (v <= PROTO_MAX_TX)
        *tx_len = v;
      proto_reset();
      break;
    }
  }
}

void proto_enable(void)
{
  proto_blocked = 0;
}
