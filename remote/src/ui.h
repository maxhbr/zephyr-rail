#pragma once

#include "rail_status.h"

/**
 * @brief LVGL user interface of the rail remote.
 *
 * All functions except onRailStatus() must be called from the LVGL thread
 * (with the LVGL mutex held when LV_Z_LVGL_MUTEX is on). onRailStatus() is
 * safe to call from any thread; it hands the message to the LVGL work queue.
 */
namespace Ui {

/** Build the widget tree. Call once after LVGL is initialised. */
void init();

/** Connection state changed (RailClient::State as int). */
void onRailState(int state);

/** Status line arrived from the rail (any thread). */
void onRailStatus(const char *data, size_t len);

} // namespace Ui
