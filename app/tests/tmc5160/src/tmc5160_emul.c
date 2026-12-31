/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Model of the TMC5160 registers and ramp generator, as far as the driver uses
 * them. Written against the datasheet behaviour, not against the driver.
 */

#define DT_DRV_COMPAT adi_tmc5160

#include "tmc5160_emul.h"

#include <math.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/spi_emul.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>

#define FCLK 12000000.0
#define STEP_S 0.0001

static uint32_t regs[128];
static uint32_t pending_reply;
static bool powered;
static double position;
static double velocity;
static double max_speed;
static double max_position;
static int64_t last_us;

static void chip_reset(void) {
  memset(regs, 0, sizeof(regs));
  regs[0x01] = 1;          /* GSTAT: reset */
  regs[0x04] = 0x30000000; /* IOIN: version */
  regs[0x6C] = 0x10410150; /* CHOPCONF */
  position = 0;
  velocity = 0;
}

static void ramp_step(void) {
  const double vmax = regs[0x27] * FCLK / 16777216.0;
  const double accel = regs[0x26] * FCLK * FCLK / 2199023255552.0;
  const double dv = accel * STEP_S;
  double wanted = 0;

  switch (regs[0x20]) {
  case 0: {
    const double distance = (int32_t)regs[0x2D] - position;
    const double braking = sqrt(2 * accel * fabs(distance));

    if (fabs(distance) <= fabs(velocity) * STEP_S + 0.5 &&
        fabs(velocity) <= 2 * dv + 100) {
      position = (int32_t)regs[0x2D];
      velocity = 0;
      return;
    }
    wanted = copysign(fmin(vmax, braking), distance);
    break;
  }
  case 1:
    wanted = vmax;
    break;
  case 2:
    wanted = -vmax;
    break;
  default:
    return; /* hold: velocity stays as it is */
  }
  velocity += CLAMP(wanted - velocity, -dv, dv);
  position += velocity * STEP_S;
  max_speed = fmax(max_speed, fabs(velocity));
  max_position = fmax(max_position, position);
}

static void advance(void) {
  const int64_t now = k_ticks_to_us_floor64(k_uptime_ticks());

  for (; powered && last_us + 100 <= now; last_us += 100) {
    ramp_step();
  }
  if (!powered) {
    last_us = now;
  }
  regs[0x21] = (uint32_t)(int32_t)lround(position);
  regs[0x35] =
      (regs[0x21] == regs[0x2D] ? BIT(9) : 0) | (velocity == 0 ? BIT(10) : 0);
}

static int emul_io(const struct emul *target, const struct spi_config *config,
                   const struct spi_buf_set *tx, const struct spi_buf_set *rx) {
  const uint8_t *in = tx->buffers[0].buf;
  uint8_t *out = rx->buffers[0].buf;
  const uint8_t reg = in[0] & 0x7F;
  const uint32_t value = sys_get_be32(&in[1]);

  if (tx->buffers[0].len != 5 || !(config->operation & SPI_MODE_CPOL) ||
      !(config->operation & SPI_MODE_CPHA)) {
    return -EINVAL;
  }
  if (!powered) {
    memset(out, 0, 5);
    return 0;
  }

  advance();
  out[0] = regs[0x01] & 0x3;
  sys_put_be32(pending_reply, &out[1]);

  if (!(in[0] & 0x80)) {
    pending_reply = regs[reg];
    return 0;
  }
  pending_reply = value;
  switch (reg) {
  case 0x01: /* write 1 to clear */
    regs[reg] &= ~value;
    break;
  case 0x21:
    position = (int32_t)value;
    break;
  case 0x04:
  case 0x35:
    break;
  default:
    regs[reg] = value;
  }
  advance();
  return 0;
}

void tmc5160_emul_power(bool on) {
  advance();
  if (on && !powered) {
    chip_reset();
  }
  powered = on;
}

uint32_t tmc5160_emul_get(uint8_t reg) {
  advance();
  return regs[reg];
}

void tmc5160_emul_set_gstat(uint32_t flags) { regs[0x01] |= flags; }
double tmc5160_emul_max_speed(void) { return max_speed; }
int32_t tmc5160_emul_max_position(void) { return (int32_t)max_position; }

void tmc5160_emul_reset_stats(void) {
  advance();
  max_speed = 0;
  max_position = position;
}

static int emul_init(const struct emul *target, const struct device *parent) {
  powered = true;
  chip_reset();
  /* as if only the MCU was reset during a movement */
  regs[0x01] = 0;
  regs[0x20] = 1;
  regs[0x26] = 1000;
  regs[0x27] = 20000;
  velocity = 14000;
  position = 5000;
  return 0;
}

static const struct spi_emul_api emul_api = {.io = emul_io};

EMUL_DT_INST_DEFINE(0, emul_init, NULL, NULL, &emul_api, NULL);
