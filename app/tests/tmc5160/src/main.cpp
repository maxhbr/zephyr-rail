/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include "stepper_with_target/StepperWithTarget.h"
#include "tmc5160_emul.h"

#include <cmath>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/ztest.h>

#define NODE DT_NODELABEL(stepper_motor)

static const struct device *dev = DEVICE_DT_GET(NODE);
static const struct gpio_dt_spec en = GPIO_DT_SPEC_GET(NODE, en_gpios);
static constexpr int USTEPS_PER_REV = 400 * 256;

/* 0 on the pin enables the bridges */
static bool bridges_on() {
  return gpio_emul_output_get(en.port, en.pin) == 0 &&
         (tmc5160_emul_get(0x6C) & 0xF) != 0;
}

static StepperWithTarget &rail() {
  static StepperWithTarget stepper(dev, 1, USTEPS_PER_REV);
  return stepper;
}

static void before(void *) {
  tmc5160_emul_power(true);
  zassert_ok(rail().disable());
  zassert_ok(rail().enable());
  zassert_ok(stepper_set_reference_position(dev, 0));
  rail().set_target_position_nm(0);
  rail().note_motion_stop();
  zassert_ok(rail().set_speed(StepperSpeed::MEDIUM));
  tmc5160_emul_reset_stats();
}

ZTEST(tmc5160, test_a_initial_configuration) {
  zassert_true(device_is_ready(dev));
  zassert_equal(tmc5160_emul_get(0x00), BIT(2), "StealthChop only");
  zassert_equal(tmc5160_emul_get(0x01), 0, "status not cleared");
  /* 325 mV / 75 mOhm / sqrt(2) = 3064 mA at full scale */
  const uint32_t scaler = tmc5160_emul_get(0x0B);
  const uint32_t currents = tmc5160_emul_get(0x10);
  const double full = 0.325 / 0.075 / std::sqrt(2.0) * 1000 * scaler / 256;
  const double run = full * (((currents >> 8) & 0x1F) + 1) / 32;
  const double hold = full * ((currents & 0x1F) + 1) / 32;
  zassert_true(scaler >= 128);
  zassert_between_inclusive((int)run, 940, 1000);
  zassert_between_inclusive((int)hold, 450, 500);
  zassert_equal((tmc5160_emul_get(0x6C) >> 24) & 0xF, 0, "256 microsteps");
}

ZTEST(tmc5160, test_enable_and_disable) {
  zassert_true(bridges_on());
  zassert_ok(rail().disable());
  zassert_false(bridges_on());
  zassert_equal(gpio_emul_output_get(en.port, en.pin), 1);
  zassert_not_ok(stepper_move_to(dev, 100));
  zassert_ok(rail().enable());
  zassert_true(bridges_on());
}

ZTEST(tmc5160, test_moves_to_target_with_requested_speed) {
  rail().set_target_position_nm(1000000); /* one revolution */
  rail().step_towards_target();
  zassert_true(rail().is_moving_now());
  rail().wait_and_pause();
  zassert_equal(rail().get_position(), USTEPS_PER_REV);
  zassert_false(rail().is_moving_now());
  /* 10 rpm */
  zassert_within(tmc5160_emul_max_speed(), USTEPS_PER_REV / 6.0, 30);

  tmc5160_emul_reset_stats();
  zassert_ok(rail().set_speed(StepperSpeed::SLOW));
  rail().set_target_position_nm(500000);
  rail().step_towards_target();
  rail().wait_and_pause();
  zassert_equal(rail().get_position(), USTEPS_PER_REV / 2);
  zassert_within(tmc5160_emul_max_speed(), USTEPS_PER_REV / 12.0, 30);
}

ZTEST(tmc5160, test_completion_event_without_waiting) {
  rail().set_target_position_nm(-10000);
  rail().step_towards_target();
  zassert_true(rail().is_moving_now());
  k_msleep(2000);
  zassert_false(rail().is_moving_now());
  zassert_equal(rail().get_position(), -USTEPS_PER_REV / 100);
}

ZTEST(tmc5160, test_stack_of_small_steps) {
  for (int i = 1; i <= 20; i++) {
    rail().set_target_position_nm(i * 5000);
    rail().step_towards_target();
    rail().wait_and_pause();
    zassert_equal(rail().get_position(), i * 512);
  }
}

ZTEST(tmc5160, test_retarget_while_moving) {
  rail().set_target_position_nm(1000000);
  rail().step_towards_target();
  k_msleep(1500);
  rail().set_target_position_nm(100000);
  rail().step_towards_target();
  rail().wait_and_pause();
  zassert_equal(rail().get_position(), USTEPS_PER_REV / 10);
}

ZTEST(tmc5160, test_stop_and_continue) {
  bool moving;

  rail().set_target_position_nm(1000000);
  rail().step_towards_target();
  k_msleep(2000);
  rail().pause();
  const int stopped_at = rail().get_position();
  zassert_ok(stepper_is_moving(dev, &moving));
  zassert_false(moving);
  zassert_between_inclusive(stopped_at, 1000, USTEPS_PER_REV - 1000);
  k_msleep(1000);
  zassert_equal(rail().get_position(), stopped_at, "moved after stop");

  /* the next movement must not run towards the old target first */
  tmc5160_emul_reset_stats();
  rail().set_target_position_nm(0);
  rail().step_towards_target();
  rail().wait_and_pause();
  zassert_equal(rail().get_position(), 0);
  zassert_true(tmc5160_emul_max_position() <= stopped_at);
}

ZTEST(tmc5160, test_power_loss_at_standstill) {
  rail().set_target_position_nm(100000);
  rail().step_towards_target();
  rail().wait_and_pause();

  tmc5160_emul_power(false);
  zassert_equal(rail().get_position(), USTEPS_PER_REV / 10);
  tmc5160_emul_power(true);
  zassert_equal(rail().get_position(), USTEPS_PER_REV / 10);

  tmc5160_emul_reset_stats();
  rail().set_target_position_nm(0);
  rail().step_towards_target();
  zassert_true(bridges_on());
  zassert_not_equal(tmc5160_emul_get(0x10), 0, "current not restored");
  rail().wait_and_pause();
  zassert_equal(rail().get_position(), 0);
  zassert_true(tmc5160_emul_max_position() <= USTEPS_PER_REV / 10);
}

ZTEST(tmc5160, test_power_loss_while_moving) {
  rail().set_target_position_nm(1000000);
  rail().step_towards_target();
  k_msleep(1000);
  const int lost_at = rail().get_position();
  tmc5160_emul_power(false);
  rail().wait_and_pause(); /* must not hang */
  zassert_false(rail().is_moving_now());
  zassert_false(rail().is_enabled());
  zassert_not_ok(rail().enable());
  tmc5160_emul_power(true);
  zassert_ok(rail().enable());
  zassert_true(lost_at > 1000);
  zassert_within(rail().get_position(), lost_at, 500);
}

ZTEST(tmc5160, test_driver_error_switches_off) {
  rail().set_target_position_nm(1000000);
  rail().step_towards_target();
  k_msleep(500);
  tmc5160_emul_set_gstat(BIT(1));
  k_msleep(100);
  zassert_false(bridges_on());
  zassert_false(rail().is_enabled());
  zassert_false(rail().is_moving_now());
}

ZTEST_SUITE(tmc5160, NULL, NULL, before, NULL, NULL);
