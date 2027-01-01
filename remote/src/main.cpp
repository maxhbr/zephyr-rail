#include "rail_link.h"
#include "ui.h"
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, CONFIG_LOG_DEFAULT_LEVEL);

namespace {

// The display drivers start blanked: the ILI9342C stays in display-off (a lit
// but white panel) and the SDL window keeps its transparency grid until the
// application turns the display on. LVGL only does this by itself for
// e-paper displays.
int turnDisplayOn() {
  const struct device *display = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
  if (!device_is_ready(display)) {
    LOG_ERR("display not ready");
    return -ENODEV;
  }
  return display_blanking_off(display);
}

} // namespace

int main() {
  if (int err = RailLink::init(); err != 0) {
    LOG_ERR("Rail link init failed: %d", err);
  }
  if (int err = turnDisplayOn(); err != 0) {
    LOG_ERR("Turning the display on failed: %d", err);
  }
  Ui::init();
  LOG_INF("rail remote ready");

  // Look for the rail once, so the desk remote reconnects by itself. If
  // nothing is found, or the connection fails, the remote stays idle until
  // Connect is pressed.
  k_sleep(K_MSEC(500));
  LOG_INF("looking for the rail");
  RailLink::startScan();
  return 0;
}
