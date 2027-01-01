#include "rail_client.h"
#include "ui.h"
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, CONFIG_LOG_DEFAULT_LEVEL);

int main() {
  if (int err = RailClient::init(); err != 0) {
    LOG_ERR("Bluetooth init failed: %d", err);
  }
  Ui::init();
  LOG_INF("rail remote ready");
  return 0;
}
