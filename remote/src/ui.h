#pragma once

#include "rail_status.h"

/**
 * @brief LVGL user interface of the rail remote.
 *
 * init() may be called from any thread: it takes the LVGL mutex. The status
 * and state callbacks may be called from any thread; they hand the message to
 * a work item that takes the LVGL mutex before touching any widget.
 */
namespace Ui {

/** Build the widget tree. Call once after LVGL is initialised. */
void init();

/** Connection state changed (RailClient::State as int). */
void onRailState(int state);

/** Status line arrived from the rail (any thread). */
void onRailStatus(const char *data, size_t len);

} // namespace Ui
