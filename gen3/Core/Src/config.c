/*
 * config.c - persistent configuration in the last flash page (Gen3 LPSU,
 * image 0x4910-0x4af4)
 *
 * Reconstructed from the reference image; see analysis/LAYOUT.md for
 * provenance.  The 64-byte block holds the configuration header, the
 * interface calibration points and a CRC over the first 60 bytes.
 */
#include <string.h>
#include "main.h"
#include "app.h"

#define CONFIG_ADDR 0x0800f800UL
#define CONFIG_PAGE 31

typedef struct {
  config_header_t hdr;     /* 0x00 */
  calib_points_t points;   /* 0x08 */
  uint32_t crc;            /* 0x3c */
} config_t;

#define FLASH_CONFIG ((const config_t *)CONFIG_ADDR)

static config_t cfg;
static CRC_HandleTypeDef *cfg_crc;

static bool config_write(void)
{
  uint32_t crc;
  uint32_t off;
  HAL_StatusTypeDef st;

  crc = HAL_CRC_Calculate(cfg_crc, (uint32_t *)&cfg, 60);
  if (FLASH_CONFIG->crc == crc &&
      FLASH_CONFIG->hdr.flags.raw == cfg.hdr.flags.raw &&
      FLASH_CONFIG->hdr.word1.raw == cfg.hdr.word1.raw &&
      memcmp(&cfg, FLASH_CONFIG, 60) == 0) {
    debug_print("Config equal!\r\n");
    return true;
  }
  cfg.crc = crc;
  if (FLASH_WaitForLastOperation(100) != HAL_OK)
    return false;
  if (HAL_FLASH_Unlock() != HAL_OK)
    return false;
  if (FLASH_WaitForLastOperation(100) != HAL_OK)
    return false;
  FLASH_PageErase(FLASH_BANK_1, CONFIG_PAGE);
  if (FLASH_WaitForLastOperation(100) != HAL_OK)
    return false;
  CLEAR_BIT(FLASH->CR, FLASH_CR_PER);
  off = 0;
  while (1) {
    uint32_t addr = CONFIG_ADDR + off;
    if (off == sizeof(cfg))
      return HAL_FLASH_Lock() == HAL_OK;
    st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr,
                           *(uint64_t *)((uint8_t *)&cfg + off));
    off += 8;
    if (st != HAL_OK)
      break;
  }
  HAL_FLASH_Lock();
  return false;
}

void config_defaults(void)
{
  memset(&cfg, 0, sizeof(cfg));
  cfg.hdr.flags.mode = STES_DEFAULT_MODE;
  cfg.hdr.flags.param = 3;
  cfg.hdr.word1.lo = 1000;
  cfg.hdr.word1.max_level = 600;
}

config_header_t config_get(void)
{
  if (!cfg_crc)
    config_defaults();
  return cfg.hdr;
}

calib_points_t *config_points(int channel)
{
  (void)channel;
  if (!cfg_crc)
    config_defaults();
  return &cfg.points;
}

int config_set(config_header_t header)
{
  cfg.hdr = header;
  if (!cfg_crc)
    return false;
  return config_write();
}

void config_init(CRC_HandleTypeDef *hcrc)
{
  int ok = 0;

  cfg_crc = hcrc;
  if (HAL_CRC_Calculate(hcrc, (uint32_t *)CONFIG_ADDR, 60) == FLASH_CONFIG->crc) {
    cfg.hdr = FLASH_CONFIG->hdr;
    memcpy(&cfg.points, &FLASH_CONFIG->points, sizeof(cfg.points));
    ok++;
  }
  debug_print("Flash config struct is %d bytes, %saligned\r\n", (int)sizeof(cfg),
              sizeof(cfg) % 8 ? "NOT " : "");
  if (!ok) {
    debug_print("Config not OK, default set. ");
    config_defaults();
    if (!config_write())
      debug_print("Flash WR not OK\r\n");
    else
      debug_print("Flash WR OK\r\n");
  } else {
    debug_print("Config OK, max lvl %d, %scalibrated!\r\n", cfg.hdr.word1.max_level,
                cfg.hdr.flags.uncalibrated ? "NOT " : "");
  }
}
