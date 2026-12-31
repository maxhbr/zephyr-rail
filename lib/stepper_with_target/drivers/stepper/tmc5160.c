/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * TMC5160 stepper driver, using the internal ramp generator over SPI.
 *
 * The adi,tmc51xx driver of Zephyr v4.3 knows the same motion registers, but it
 * does not drive DRV_ENN, does not set the current scaler, has no
 * set_microstep_interval() and leaves VMAX at 0 after stop().
 */

#define DT_DRV_COMPAT adi_tmc5160

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/stepper.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(tmc5160, CONFIG_STEPPER_LOG_LEVEL);

/* Registers, see docs/TMC5160-BOB_V1.2/TMC5160_HW_Abstraction.h */
#define REG_GCONF 0x00
#define REG_GSTAT 0x01
#define REG_IOIN 0x04
#define REG_GLOBAL_SCALER 0x0B
#define REG_IHOLD_IRUN 0x10
#define REG_TPOWERDOWN 0x11
#define REG_RAMPMODE 0x20
#define REG_XACTUAL 0x21
#define REG_VSTART 0x23
#define REG_A1 0x24
#define REG_V1 0x25
#define REG_AMAX 0x26
#define REG_VMAX 0x27
#define REG_DMAX 0x28
#define REG_D1 0x2A
#define REG_VSTOP 0x2B
#define REG_TZEROWAIT 0x2C
#define REG_XTARGET 0x2D
#define REG_SWMODE 0x34
#define REG_RAMPSTAT 0x35
#define REG_CHOPCONF 0x6C
#define REG_DRV_STATUS 0x6F
#define REG_WRITE BIT(7)

#define GCONF_EN_PWM_MODE BIT(2)
#define GCONF_SHAFT BIT(4)

#define GSTAT_RESET BIT(0)
#define GSTAT_DRV_ERR BIT(1)
#define GSTAT_UV_CP BIT(2)

#define IOIN_VERSION GENMASK(31, 24)
#define TMC5160_VERSION 0x30

#define RAMPMODE_POSITION 0
#define RAMPMODE_VELOCITY_POSITIVE 1
#define RAMPMODE_VELOCITY_NEGATIVE 2

#define RAMPSTAT_POSITION_REACHED BIT(9)
#define RAMPSTAT_VZERO BIT(10)

/* TOFF=3, HSTRT=4, HEND=1, TBL=2: the usual SpreadCycle starting point */
#define CHOPCONF_BASE 0x000100C0
#define CHOPCONF_TOFF_ON 3
#define CHOPCONF_MRES GENMASK(27, 24)
#define CHOPCONF_INTPOL BIT(28)

#define IHOLD_IRUN_IHOLD GENMASK(4, 0)
#define IHOLD_IRUN_IRUN GENMASK(12, 8)
#define IHOLD_IRUN_IHOLDDELAY GENMASK(19, 16)

#define VMAX_LIMIT 8388096
#define AMAX_LIMIT 65535

/* The chip needs its supply first, which may rise together with ours */
#define PROBE_ATTEMPTS 10
#define PROBE_DELAY K_MSEC(50)
#define POLL_INTERVAL K_MSEC(10)
#define STOP_POLL_MS 2
#define STOP_TIMEOUT_MS 5000

/* RMS current at full scale: 325 mV / Rsense / sqrt(2) */
#define FULL_SCALE_MA(rsense_uohm)                                             \
  ((uint32_t)(325000000000ULL / 1414ULL / (rsense_uohm)))

struct tmc5160_config {
  struct spi_dt_spec spi;
  struct gpio_dt_spec en_pin;
  uint32_t clock_frequency;
  uint32_t rsense_uohm;
  uint32_t run_ma;
  uint32_t hold_ma;
  uint32_t acceleration;
  uint16_t micro_step_res;
  bool stealth_chop;
  bool invert_direction;
};

struct tmc5160_data {
  const struct device *dev;
  struct k_mutex lock;
  struct k_work_delayable poll_work;
  stepper_event_callback_t callback;
  void *callback_user_data;
  uint32_t vmax;
  int32_t last_position;
  bool enabled;
  bool moving;
};

/* ------------------------------------------------------------------------- */
/* Register access. Datagrams are 40 bit: address and 32 bit of data. */

static int transfer(const struct device *dev, uint8_t address, uint32_t value,
                    uint32_t *reply) {
  const struct tmc5160_config *config = dev->config;
  uint8_t tx[5] = {address};
  uint8_t rx[5] = {0};
  const struct spi_buf tx_buf = {.buf = tx, .len = sizeof(tx)};
  const struct spi_buf rx_buf = {.buf = rx, .len = sizeof(rx)};
  const struct spi_buf_set tx_set = {.buffers = &tx_buf, .count = 1};
  const struct spi_buf_set rx_set = {.buffers = &rx_buf, .count = 1};
  int ret;

  sys_put_be32(value, &tx[1]);
  ret = spi_transceive_dt(&config->spi, &tx_set, &rx_set);
  if (ret < 0) {
    LOG_ERR("SPI transfer failed: %d", ret);
    return ret;
  }
  if (reply != NULL) {
    *reply = sys_get_be32(&rx[1]);
  }
  return 0;
}

static int reg_write(const struct device *dev, uint8_t reg, uint32_t value) {
  return transfer(dev, reg | REG_WRITE, value, NULL);
}

/* The reply to a read request is sent with the following datagram */
static int reg_read(const struct device *dev, uint8_t reg, uint32_t *value) {
  int ret = transfer(dev, reg, 0, NULL);

  return ret < 0 ? ret : transfer(dev, reg, 0, value);
}

struct reg_value {
  uint8_t reg;
  uint32_t value;
};

static int reg_write_all(const struct device *dev, const struct reg_value *regs,
                         size_t count) {
  for (size_t i = 0; i < count; i++) {
    int ret = reg_write(dev, regs[i].reg, regs[i].value);
    if (ret < 0) {
      return ret;
    }
  }
  return 0;
}

/* ------------------------------------------------------------------------- */
/* Unit conversion */

/* VMAX is in microsteps per 2^24 clocks */
static uint32_t interval_to_vmax(uint64_t interval_ns, uint32_t fclk) {
  const uint64_t numerator = (uint64_t)NSEC_PER_SEC << 24;

  if (interval_ns >= numerator / fclk) {
    return 1;
  }
  return MIN(numerator / (interval_ns * fclk), VMAX_LIMIT);
}

/* AMAX is in microsteps per 2^41 clocks^2 */
static uint32_t acceleration_to_amax(uint32_t acceleration, uint32_t fclk) {
  const uint64_t unit = ((uint64_t)fclk * fclk) >> 24; /* scaled by 2^17 */

  return CLAMP(((uint64_t)acceleration << 17) / unit, 1, AMAX_LIMIT);
}

/* IRUN/IHOLD value (n+1)/32 for a current, rounded down */
static uint32_t current_to_cs(uint32_t ma, uint32_t scaler, uint32_t full_ma) {
  uint32_t cs = ma * 32 / (full_ma * scaler / 256);

  return CLAMP(cs, 1, 32) - 1;
}

/* ------------------------------------------------------------------------- */
/* Chip state, all of these need the lock */

static int set_driver_stage(const struct device *dev, bool on) {
  const struct tmc5160_config *config = dev->config;
  uint32_t chopconf = CHOPCONF_BASE;
  int ret;
  int ret_pin = 0;

  chopconf |= FIELD_PREP(CHOPCONF_MRES, 8 - LOG2(config->micro_step_res));
  chopconf |= CHOPCONF_INTPOL;
  chopconf |= on ? CHOPCONF_TOFF_ON : 0;

  /* TOFF=0 switches the bridges off, also if DRV_ENN is not connected */
  ret = reg_write(dev, REG_CHOPCONF, chopconf);
  if (config->en_pin.port != NULL) {
    ret_pin = gpio_pin_set_dt(&config->en_pin, on && ret == 0);
  }
  return ret < 0 ? ret : ret_pin;
}

static int check_version(const struct device *dev) {
  uint32_t ioin;
  int ret = reg_read(dev, REG_IOIN, &ioin);

  if (ret < 0) {
    return ret;
  }
  return FIELD_GET(IOIN_VERSION, ioin) == TMC5160_VERSION ? 0 : -EIO;
}

/* Ramp down and wait for standstill */
static int halt(const struct device *dev) {
  uint32_t rampstat;
  int ret;

  const struct reg_value regs[] = {
      {REG_VMAX, 0},
      {REG_RAMPMODE, RAMPMODE_VELOCITY_POSITIVE},
  };
  ret = reg_write_all(dev, regs, ARRAY_SIZE(regs));

  for (int ms = 0; ret == 0 && ms < STOP_TIMEOUT_MS; ms += STOP_POLL_MS) {
    ret = reg_read(dev, REG_RAMPSTAT, &rampstat);
    if (ret == 0 && (rampstat & RAMPSTAT_VZERO)) {
      return 0;
    }
    k_msleep(STOP_POLL_MS);
  }
  return ret < 0 ? ret : -ETIMEDOUT;
}

/* Hold the given position. The motor must be at standstill. */
static int hold_position(const struct device *dev, int32_t position) {
  struct tmc5160_data *data = dev->data;
  const struct reg_value regs[] = {
      /* XTARGET before RAMPMODE, or it would run to the previous target */
      {REG_XACTUAL, (uint32_t)position},
      {REG_XTARGET, (uint32_t)position},
      {REG_RAMPMODE, RAMPMODE_POSITION},
      {REG_VMAX, data->vmax},
  };

  data->last_position = position;
  return reg_write_all(dev, regs, ARRAY_SIZE(regs));
}

/* Write the complete configuration, leaves the motor unpowered */
static int configure(const struct device *dev, int32_t position) {
  const struct tmc5160_config *config = dev->config;
  const uint32_t full_ma = FULL_SCALE_MA(config->rsense_uohm);
  const uint32_t amax =
      acceleration_to_amax(config->acceleration, config->clock_frequency);
  /* values below 128 are not recommended, IRUN covers the rest */
  const uint32_t scaler = CLAMP(config->run_ma * 256 / full_ma, 128, 256);
  const uint32_t irun = current_to_cs(config->run_ma, scaler, full_ma);
  const uint32_t ihold = current_to_cs(config->hold_ma, scaler, full_ma);
  int ret;

  const struct reg_value regs[] = {
      {REG_GCONF, (config->stealth_chop ? GCONF_EN_PWM_MODE : 0) |
                      (config->invert_direction ? GCONF_SHAFT : 0)},
      {REG_GLOBAL_SCALER, scaler == 256 ? 0 : scaler},
      {REG_IHOLD_IRUN, FIELD_PREP(IHOLD_IRUN_IHOLD, ihold) |
                           FIELD_PREP(IHOLD_IRUN_IRUN, irun) |
                           FIELD_PREP(IHOLD_IRUN_IHOLDDELAY, 6)},
      {REG_TPOWERDOWN, 10},
      /* REFL and REFR are not connected */
      {REG_SWMODE, 0},
      /* V1=0: plain trapezoidal ramp. D1 and VSTOP must not be 0 */
      {REG_VSTART, 0},
      {REG_A1, amax},
      {REG_V1, 0},
      {REG_AMAX, amax},
      {REG_DMAX, amax},
      {REG_D1, amax},
      {REG_VSTOP, 10},
      {REG_TZEROWAIT, 0},
  };

  ret = set_driver_stage(dev, false);
  if (ret == 0) {
    ret = reg_write_all(dev, regs, ARRAY_SIZE(regs));
  }
  /* the ramp may still be running if only the MCU was reset */
  if (ret == 0) {
    ret = halt(dev);
  }
  if (ret == 0) {
    ret = hold_position(dev, position);
  }
  /* flags are cleared by writing 1 */
  if (ret == 0) {
    ret = reg_write(dev, REG_GSTAT, GSTAT_RESET | GSTAT_DRV_ERR | GSTAT_UV_CP);
  }
  if (ret < 0) {
    LOG_ERR("Configuration failed: %d", ret);
    return ret;
  }
  LOG_DBG("scaler=%u irun=%u ihold=%u amax=%u", scaler, irun, ihold, amax);
  return 0;
}

/* Check that the chip responds and has not lost its configuration */
static int check_chip(const struct device *dev) {
  uint32_t gstat;
  int ret = check_version(dev);

  if (ret == 0) {
    ret = reg_read(dev, REG_GSTAT, &gstat);
  }
  if (ret < 0) {
    LOG_ERR("TMC5160 does not respond, check motor supply and wiring");
    return -EIO;
  }
  return (gstat & GSTAT_RESET) ? -ENODATA : 0;
}

/* As check_chip(), but sets the chip up again after a power loss */
static int ensure_configured(const struct device *dev) {
  struct tmc5160_data *data = dev->data;
  int ret = check_chip(dev);

  if (ret != -ENODATA) {
    return ret;
  }
  LOG_WRN("TMC5160 lost power, continuing at the last known position %d",
          data->last_position);
  ret = configure(dev, data->last_position);
  if (ret == 0 && data->enabled) {
    ret = set_driver_stage(dev, true);
  }
  return ret;
}

/* ------------------------------------------------------------------------- */
/* Observe the running movement */

static void log_driver_error(const struct device *dev) {
  uint32_t gstat = 0;
  uint32_t drv_status = 0;

  (void)reg_read(dev, REG_GSTAT, &gstat);
  (void)reg_read(dev, REG_DRV_STATUS, &drv_status);
  LOG_ERR("Driver error, GSTAT=0x%02x DRV_STATUS=0x%08x", gstat, drv_status);
  (void)reg_write(dev, REG_GSTAT, GSTAT_DRV_ERR | GSTAT_UV_CP);
}

static void poll_work_handler(struct k_work *work) {
  struct k_work_delayable *dwork = k_work_delayable_from_work(work);
  struct tmc5160_data *data =
      CONTAINER_OF(dwork, struct tmc5160_data, poll_work);
  const struct device *dev = data->dev;
  enum stepper_event event = STEPPER_EVENT_STEPS_COMPLETED;
  uint32_t gstat = 0;
  uint32_t rampstat = 0;
  uint32_t position = 0;
  bool done = false;

  k_mutex_lock(&data->lock, K_FOREVER);
  if (data->moving) {
    if (check_chip(dev) < 0 || reg_read(dev, REG_GSTAT, &gstat) < 0 ||
        reg_read(dev, REG_RAMPSTAT, &rampstat) < 0 ||
        reg_read(dev, REG_XACTUAL, &position) < 0) {
      LOG_ERR("Lost the TMC5160 while moving");
      event = STEPPER_EVENT_FAULT_DETECTED;
    } else if (gstat & (GSTAT_DRV_ERR | GSTAT_UV_CP)) {
      /* the bridges are off, so the counted steps are not executed */
      log_driver_error(dev);
      event = STEPPER_EVENT_FAULT_DETECTED;
    }

    if (event == STEPPER_EVENT_FAULT_DETECTED) {
      (void)set_driver_stage(dev, false);
      data->enabled = false;
      done = true;
    } else {
      /* to continue from here in case of a power loss */
      data->last_position = (int32_t)position;
      done = rampstat & RAMPSTAT_POSITION_REACHED;
    }

    if (done) {
      data->moving = false;
    } else {
      k_work_reschedule(&data->poll_work, POLL_INTERVAL);
    }
  }
  k_mutex_unlock(&data->lock);

  if (done && data->callback != NULL) {
    data->callback(dev, event, data->callback_user_data);
  }
}

/* ------------------------------------------------------------------------- */
/* Stepper API */

static int tmc5160_enable(const struct device *dev) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = ensure_configured(dev);
  if (ret == 0) {
    ret = set_driver_stage(dev, true);
  }
  data->enabled = ret == 0;
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_disable(const struct device *dev) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = set_driver_stage(dev, false);
  data->enabled = false;
  k_mutex_unlock(&data->lock);
  return ret;
}

static int read_position(const struct device *dev, int32_t *position) {
  struct tmc5160_data *data = dev->data;
  uint32_t value;
  int ret = check_chip(dev);

  if (ret == 0) {
    ret = reg_read(dev, REG_XACTUAL, &value);
  }
  if (ret == 0) {
    data->last_position = (int32_t)value;
  }
  /* a chip without power reads as 0, which would be a wrong position */
  *position = data->last_position;
  return 0;
}

static int tmc5160_get_actual_position(const struct device *dev,
                                       int32_t *position) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = read_position(dev, position);
  k_mutex_unlock(&data->lock);
  return ret;
}

static int move_to_locked(const struct device *dev, int32_t position) {
  struct tmc5160_data *data = dev->data;
  int ret;

  if (!data->enabled) {
    LOG_ERR("Cannot move, stepper is not enabled");
    return -ECANCELED;
  }

  ret = ensure_configured(dev);
  if (ret == 0) {
    const struct reg_value regs[] = {
        {REG_XTARGET, (uint32_t)position},
        {REG_VMAX, data->vmax},
        {REG_RAMPMODE, RAMPMODE_POSITION},
    };
    ret = reg_write_all(dev, regs, ARRAY_SIZE(regs));
  }
  if (ret == 0) {
    data->moving = true;
    k_work_reschedule(&data->poll_work, POLL_INTERVAL);
  }
  return ret;
}

static int tmc5160_move_to(const struct device *dev, int32_t position) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = move_to_locked(dev, position);
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_move_by(const struct device *dev, int32_t micro_steps) {
  struct tmc5160_data *data = dev->data;
  int32_t position;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = read_position(dev, &position);
  if (ret == 0) {
    ret = move_to_locked(dev, position + micro_steps);
  }
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_run(const struct device *dev,
                       enum stepper_direction direction) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = data->enabled ? ensure_configured(dev) : -ECANCELED;
  if (ret == 0) {
    const struct reg_value regs[] = {
        {REG_VMAX, data->vmax},
        {REG_RAMPMODE, direction == STEPPER_DIRECTION_POSITIVE
                           ? RAMPMODE_VELOCITY_POSITIVE
                           : RAMPMODE_VELOCITY_NEGATIVE},
    };
    data->moving = false; /* there is no target to wait for */
    ret = reg_write_all(dev, regs, ARRAY_SIZE(regs));
  }
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_stop(const struct device *dev) {
  struct tmc5160_data *data = dev->data;
  int32_t position;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  data->moving = false;
  ret = ensure_configured(dev);
  if (ret == 0) {
    ret = halt(dev);
  }
  if (ret == 0) {
    ret = read_position(dev, &position);
  }
  if (ret == 0) {
    ret = hold_position(dev, position);
  }
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_is_moving(const struct device *dev, bool *is_moving) {
  struct tmc5160_data *data = dev->data;
  uint32_t rampstat;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  ret = reg_read(dev, REG_RAMPSTAT, &rampstat);
  k_mutex_unlock(&data->lock);
  if (ret == 0) {
    *is_moving = !(rampstat & RAMPSTAT_VZERO);
  }
  return ret;
}

static int tmc5160_set_reference_position(const struct device *dev,
                                          int32_t position) {
  struct tmc5160_data *data = dev->data;
  int ret;

  k_mutex_lock(&data->lock, K_FOREVER);
  data->moving = false;
  ret = ensure_configured(dev);
  if (ret == 0) {
    ret = halt(dev);
  }
  if (ret == 0) {
    ret = hold_position(dev, position);
  }
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_set_microstep_interval(const struct device *dev,
                                          uint64_t interval_ns) {
  const struct tmc5160_config *config = dev->config;
  struct tmc5160_data *data = dev->data;
  int ret;

  if (interval_ns == 0) {
    return -EINVAL;
  }

  k_mutex_lock(&data->lock, K_FOREVER);
  data->vmax = interval_to_vmax(interval_ns, config->clock_frequency);
  ret = reg_write(dev, REG_VMAX, data->vmax);
  k_mutex_unlock(&data->lock);
  return ret;
}

static int tmc5160_set_event_callback(const struct device *dev,
                                      stepper_event_callback_t callback,
                                      void *user_data) {
  struct tmc5160_data *data = dev->data;

  data->callback_user_data = user_data;
  data->callback = callback;
  return 0;
}

static int tmc5160_init(const struct device *dev) {
  const struct tmc5160_config *config = dev->config;
  struct tmc5160_data *data = dev->data;
  int ret;

  data->dev = dev;
  k_mutex_init(&data->lock);
  k_work_init_delayable(&data->poll_work, poll_work_handler);

  if (config->en_pin.port != NULL) {
    if (!gpio_is_ready_dt(&config->en_pin)) {
      LOG_ERR("Enable pin is not ready");
      return -ENODEV;
    }
    ret = gpio_pin_configure_dt(&config->en_pin, GPIO_OUTPUT_INACTIVE);
    if (ret < 0) {
      LOG_ERR("Failed to configure enable pin: %d", ret);
      return ret;
    }
  }

  if (!spi_is_ready_dt(&config->spi)) {
    LOG_ERR("SPI bus is not ready");
    return -ENODEV;
  }

  ret = check_version(dev);
  for (int i = 1; ret < 0 && i < PROBE_ATTEMPTS; i++) {
    k_sleep(PROBE_DELAY);
    ret = check_version(dev);
  }
  if (ret < 0) {
    LOG_ERR("TMC5160 does not respond, check motor supply and wiring");
    return ret;
  }

  ret = configure(dev, 0);
  if (ret == 0) {
    LOG_INF("TMC5160 initialized, %u mA run and %u mA hold current",
            config->run_ma, config->hold_ma);
  }
  return ret;
}

static DEVICE_API(stepper, tmc5160_api) = {
    .enable = tmc5160_enable,
    .disable = tmc5160_disable,
    .move_by = tmc5160_move_by,
    .move_to = tmc5160_move_to,
    .run = tmc5160_run,
    .stop = tmc5160_stop,
    .is_moving = tmc5160_is_moving,
    .set_reference_position = tmc5160_set_reference_position,
    .get_actual_position = tmc5160_get_actual_position,
    .set_microstep_interval = tmc5160_set_microstep_interval,
    .set_event_callback = tmc5160_set_event_callback,
};

/* CPOL and CPHA: SPI mode 3 */
#define TMC5160_SPI_OP                                                         \
  (SPI_OP_MODE_MASTER | SPI_TRANSFER_MSB | SPI_MODE_CPOL | SPI_MODE_CPHA |     \
   SPI_WORD_SET(8))

#define TMC5160_DEVICE(inst)                                                   \
  BUILD_ASSERT(                                                                \
      DT_INST_PROP(inst, run_current_milliamp) <=                              \
          FULL_SCALE_MA(DT_INST_PROP(inst, sense_resistor_micro_ohms)),        \
      "run current exceeds the range of the sense resistor");                  \
  BUILD_ASSERT(DT_INST_PROP(inst, hold_current_milliamp) <=                    \
                   DT_INST_PROP(inst, run_current_milliamp),                   \
               "hold current exceeds the run current");                        \
  static struct tmc5160_data tmc5160_data_##inst;                              \
  static const struct tmc5160_config tmc5160_config_##inst = {                 \
      .spi = SPI_DT_SPEC_INST_GET(inst, TMC5160_SPI_OP),                       \
      .en_pin = GPIO_DT_SPEC_INST_GET_OR(inst, en_gpios, {0}),                 \
      .clock_frequency = DT_INST_PROP(inst, clock_frequency),                  \
      .rsense_uohm = DT_INST_PROP(inst, sense_resistor_micro_ohms),            \
      .run_ma = DT_INST_PROP(inst, run_current_milliamp),                      \
      .hold_ma = DT_INST_PROP(inst, hold_current_milliamp),                    \
      .acceleration = DT_INST_PROP(inst, acceleration),                        \
      .micro_step_res = DT_INST_PROP(inst, micro_step_res),                    \
      .stealth_chop = DT_INST_PROP(inst, stealth_chop),                        \
      .invert_direction = DT_INST_PROP(inst, invert_direction),                \
  };                                                                           \
  DEVICE_DT_INST_DEFINE(inst, tmc5160_init, NULL, &tmc5160_data_##inst,        \
                        &tmc5160_config_##inst, POST_KERNEL,                   \
                        CONFIG_STEPPER_INIT_PRIORITY, &tmc5160_api);

DT_INST_FOREACH_STATUS_OKAY(TMC5160_DEVICE)
