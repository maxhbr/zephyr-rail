#include "ui.h"

#include "rail_client.h"
#include <cstring>
#include <lvgl.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(ui, CONFIG_LOG_DEFAULT_LEVEL);

namespace {

// The default font has no "µ" glyph, so micrometres are shown as "um".
constexpr const char *kUm = " um";
constexpr size_t kLineMax = 96;

struct Widgets {
  lv_obj_t *statusDot;
  lv_obj_t *statusLabel;
  lv_obj_t *camLabel;
  lv_obj_t *posLabel;
  lv_obj_t *targetLabel;
  lv_obj_t *boundsLabel;
  lv_obj_t *stackLabel;
  lv_obj_t *stackBar;
  lv_obj_t *lastMsg;
  lv_obj_t *connectBtn;
  lv_obj_t *stopBtn;

  lv_obj_t *stepDropdown;
  lv_obj_t *pctSlider;
  lv_obj_t *pctValue;
  lv_obj_t *stackStep;
  lv_obj_t *stackCount;
  lv_obj_t *waitBefore;
  lv_obj_t *waitAfter;
  lv_obj_t *speedDropdown;
};

Widgets w = {};
RailStatus g_status;

struct Bridge {
  struct k_work work;
  struct k_spinlock lock;
  char line[kLineMax];
  size_t len;
  bool hasLine;
  bool hasState;
  int state;
};

Bridge bridge = {};
bool uiReady = false;

void onDecrement(lv_event_t *e);
void onIncrement(lv_event_t *e);

void setLabel(lv_obj_t *label, const char *text) {
  if (label != nullptr) {
    lv_label_set_text(label, text);
  }
}

void setMicrons(lv_obj_t *label, std::optional<int32_t> nm) {
  if (label == nullptr) {
    return;
  }
  if (!nm.has_value()) {
    lv_label_set_text(label, "--");
    return;
  }
  char text[40];
  formatMicrons(*nm, text, sizeof(text) - 4);
  strcat(text, kUm);
  lv_label_set_text(label, text);
}

const char *stateText(RailClient::State state) {
  switch (state) {
  case RailClient::State::Off:
    return "BT off";
  case RailClient::State::Idle:
    return "No rail";
  case RailClient::State::Scanning:
    return "Searching";
  case RailClient::State::Connecting:
    return "Connecting";
  case RailClient::State::Ready:
    return "Connected";
  }
  return "?";
}

const char *connectButtonText(RailClient::State state) {
  switch (state) {
  case RailClient::State::Idle:
    return "Connect";
  case RailClient::State::Scanning:
    return "Stop";
  case RailClient::State::Ready:
    return "Drop";
  default:
    return "...";
  }
}

void applyRailState(RailClient::State state) {
  setLabel(w.statusLabel, stateText(state));
  setLabel(lv_obj_get_child(w.connectBtn, 0), connectButtonText(state));
  lv_obj_set_style_bg_color(w.statusDot,
                            lv_palette_main(state == RailClient::State::Ready
                                                ? LV_PALETTE_GREEN
                                                : LV_PALETTE_GREY),
                            0);
  if (state == RailClient::State::Ready) {
    RailClient::sendCommand("rail status");
  }
}

void applyRailStatus() {
  if (g_status.kind == RailStatus::Kind::State) {
    setMicrons(w.posLabel, g_status.position_nm);
    setMicrons(w.targetLabel, g_status.target_nm);

    char text[72];
    if (g_status.lower_nm.has_value() && g_status.upper_nm.has_value()) {
      char lo[16];
      char hi[16];
      formatMicrons(*g_status.lower_nm, lo, sizeof(lo));
      formatMicrons(*g_status.upper_nm, hi, sizeof(hi));
      snprintf(text, sizeof(text), "%s .. %sum", lo, hi);
    } else {
      snprintf(text, sizeof(text), "-- .. -- um");
    }
    setLabel(w.boundsLabel, text);

    setLabel(w.camLabel, g_status.cam_connected ? "CAM" : "no cam");

    if (g_status.stack_running) {
      snprintf(text, sizeof(text), "Stack %u / %u", *g_status.stack_index + 1,
               *g_status.stack_length);
      setLabel(w.stackLabel, text);
      lv_bar_set_value(w.stackBar, *g_status.stackPercent(), LV_ANIM_OFF);
    } else if (g_status.stackComplete()) {
      snprintf(text, sizeof(text), "Stack done, %u shots",
               *g_status.stack_length);
      setLabel(w.stackLabel, text);
      lv_bar_set_value(w.stackBar, 100, LV_ANIM_OFF);
    } else {
      setLabel(w.stackLabel, "Stack idle");
      lv_bar_set_value(w.stackBar, 0, LV_ANIM_OFF);
    }
  }
  setLabel(w.lastMsg, g_status.text);
}

// RailClient callbacks run on the Bluetooth thread; LVGL runs in its own
// workqueue. Copy the message here and hand it to a work item.

void bridgeWorkHandler(struct k_work *work) {
  ARG_UNUSED(work);
  bool hasLine = false;
  bool hasState = false;
  char line[kLineMax];
  size_t len = 0;
  int state = 0;

  k_spinlock_key_t key = k_spin_lock(&bridge.lock);
  if (bridge.hasLine) {
    memcpy(line, bridge.line, bridge.len);
    len = bridge.len;
    bridge.hasLine = false;
    hasLine = true;
  }
  if (bridge.hasState) {
    state = bridge.state;
    bridge.hasState = false;
    hasState = true;
  }
  k_spin_unlock(&bridge.lock, key);

  if (!uiReady) {
    return;
  }
  lv_lock();
  if (hasState) {
    applyRailState(static_cast<RailClient::State>(state));
  }
  if (hasLine) {
    g_status = parseRailStatus(line, len);
    applyRailStatus();
  }
  lv_unlock();
}

void pushLine(const char *data, size_t len) {
  k_spinlock_key_t key = k_spin_lock(&bridge.lock);
  size_t copy = len < kLineMax ? len : kLineMax - 1;
  memcpy(bridge.line, data, copy);
  bridge.len = copy;
  bridge.hasLine = true;
  k_spin_unlock(&bridge.lock, key);
  k_work_submit(&bridge.work);
}

void pushState(int state) {
  k_spinlock_key_t key = k_spin_lock(&bridge.lock);
  bridge.state = state;
  bridge.hasState = true;
  k_spin_unlock(&bridge.lock, key);
  k_work_submit(&bridge.work);
}

lv_obj_t *makeLabel(lv_obj_t *parent, const char *text, int x, int y,
                    int width = 0) {
  lv_obj_t *label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_pos(label, x, y);
  if (width > 0) {
    lv_obj_set_width(label, width);
  }
  return label;
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int wid,
                     int hei, lv_event_cb_t cb) {
  lv_obj_t *btn = lv_button_create(parent);
  lv_obj_set_pos(btn, x, y);
  lv_obj_set_size(btn, wid, hei);
  lv_obj_t *label = lv_label_create(btn);
  lv_label_set_text(label, text);
  lv_obj_center(label);
  if (cb != nullptr) {
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
  }
  return btn;
}

lv_obj_t *makeSpinbox(lv_obj_t *parent, int x, int y, int min, int max,
                      int value) {
  lv_obj_t *spin = lv_spinbox_create(parent);
  lv_obj_set_pos(spin, x, y);
  lv_obj_set_size(spin, 68, 36);
  lv_spinbox_set_digit_format(spin, 6, 0);
  lv_spinbox_set_rollover(spin, false);
  lv_spinbox_set_range(spin, min, max);
  lv_spinbox_set_value(spin, value);
  return spin;
}

lv_obj_t *makeSpinStepper(lv_obj_t *parent, int x, int y, int min, int max,
                          int value, int spacing = 74) {
  lv_obj_t *spin = makeSpinbox(parent, x, y, min, max, value);
  lv_obj_t *minus =
      makeButton(parent, "-", x + spacing, y - 4, 40, 44, onDecrement);
  lv_obj_t *plus =
      makeButton(parent, "+", x + spacing + 44, y - 4, 40, 44, onIncrement);
  lv_obj_set_user_data(minus, spin);
  lv_obj_set_user_data(plus, spin);
  return spin;
}

void onDecrement(lv_event_t *e) {
  lv_spinbox_decrement(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
}

void onIncrement(lv_event_t *e) {
  lv_spinbox_increment(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
}

void onStop(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail stop");
}

void onConnect(lv_event_t *e) {
  ARG_UNUSED(e);
  switch (RailClient::state()) {
  case RailClient::State::Idle:
    RailClient::startScan();
    break;
  case RailClient::State::Scanning:
    RailClient::stopScan();
    break;
  case RailClient::State::Ready:
    RailClient::disconnect();
    break;
  default:
    break;
  }
}

// Jog distance in nanometres for the selected preset: 1, 10, 50, 100 um.
int32_t jogStepNm() {
  static const int32_t steps[] = {1000, 10000, 50000, 100000};
  uint32_t selected = lv_dropdown_get_selected(w.stepDropdown);
  return steps[selected < 4 ? selected : 0];
}

void onJogMinus(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail go_nm %d", -jogStepNm());
}

void onJogPlus(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail go_nm %d", jogStepNm());
}

void onPctSlider(lv_event_t *e) {
  lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
  int value = lv_slider_get_value(slider);
  char text[8];
  snprintf(text, sizeof(text), "%d%%", value);
  setLabel(w.pctValue, text);
  // Send once when the finger is lifted, so the rail gets one target.
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
    RailClient::sendCommand("rail go_pct %d", value);
  }
}

void onGoLower(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail go_pct 0");
}

void onGoUpper(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail go_pct 100");
}

void onStackStep(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail stack_nm %d",
                          lv_spinbox_get_value(w.stackStep));
}

void onStackCount(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail stack_count %d",
                          lv_spinbox_get_value(w.stackCount));
}

void onSetLowerHere(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail lower");
}

void onSetUpperHere(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail upper");
}

void onApplySetup(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("rail wait_before %d",
                          lv_spinbox_get_value(w.waitBefore));
  RailClient::sendCommand("rail wait_after %d",
                          lv_spinbox_get_value(w.waitAfter));
  static const char *presets[] = {"slow", "medium", "fast"};
  uint32_t speed = lv_dropdown_get_selected(w.speedDropdown);
  RailClient::sendCommand("rail set_speed %s", presets[speed < 3 ? speed : 1]);
}

void onShoot(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("cam shoot");
}

void onRecord(lv_event_t *e) {
  ARG_UNUSED(e);
  RailClient::sendCommand("cam record");
}

// RailClient invokes these on the Bluetooth thread.
void onRailStateTrampoline(RailClient::State state, void *user) {
  ARG_UNUSED(user);
  pushState(static_cast<int>(state));
}

void onRailStatusTrampoline(const char *data, size_t len, void *user) {
  ARG_UNUSED(user);
  pushLine(data, len);
}

} // namespace

// --- public API ------------------------------------------------------------

namespace Ui {

void init() {
  lv_lock();
  if (uiReady) {
    lv_unlock();
    return;
  }
  k_work_init(&bridge.work, bridgeWorkHandler);
  bridge.lock = {};

  lv_obj_t *screen = lv_screen_active();

  // Top bar (y 0..28): connection, camera, position
  w.statusDot = lv_obj_create(screen);
  lv_obj_remove_style(w.statusDot, nullptr, 0);
  lv_obj_set_pos(w.statusDot, 8, 10);
  lv_obj_set_size(w.statusDot, 12, 12);
  lv_obj_set_style_radius(w.statusDot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(w.statusDot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(w.statusDot, lv_palette_main(LV_PALETTE_GREY), 0);

  w.statusLabel = makeLabel(screen, "No rail", 26, 6, 96);
  w.camLabel = makeLabel(screen, "no cam", 130, 6, 56);
  w.posLabel = makeLabel(screen, "--", 186, 6, 132);
  lv_obj_set_style_text_align(w.posLabel, LV_TEXT_ALIGN_RIGHT, 0);

  // Pages (y 28..176)
  lv_obj_t *tabs = lv_tabview_create(screen);
  lv_obj_set_pos(tabs, 0, 28);
  lv_obj_set_size(tabs, 320, 150);
  lv_tabview_set_tab_bar_position(tabs, LV_DIR_TOP);
  lv_obj_set_style_height(lv_tabview_get_tab_bar(tabs), 26, 0);
  lv_obj_set_style_text_font(lv_tabview_get_tab_bar(tabs), LV_FONT_DEFAULT, 0);
  lv_obj_set_style_pad_all(lv_tabview_get_content(tabs), 4, 0);

  lv_obj_t *move = lv_tabview_add_tab(tabs, "Move");
  lv_obj_t *stack = lv_tabview_add_tab(tabs, "Stack");
  lv_obj_t *setup = lv_tabview_add_tab(tabs, "Setup");

  // Move page
  makeLabel(move, "Step", 4, 14);
  w.stepDropdown = lv_dropdown_create(move);
  lv_obj_set_pos(w.stepDropdown, 44, 6);
  lv_obj_set_size(w.stepDropdown, 64, 32);
  lv_dropdown_set_options(w.stepDropdown, "1um\n10um\n50um\n100um");
  lv_dropdown_set_selected(w.stepDropdown, 1);
  makeButton(move, "-", 116, 6, 48, 32, onJogMinus);
  makeButton(move, "+", 168, 6, 48, 32, onJogPlus);
  makeButton(move, "Go 0%", 222, 6, 48, 32, onGoLower);
  makeButton(move, "Go 100%", 272, 6, 48, 32, onGoUpper);

  w.pctValue = makeLabel(move, "50%", 4, 56);
  w.pctSlider = lv_slider_create(move);
  lv_obj_set_pos(w.pctSlider, 44, 56);
  lv_obj_set_size(w.pctSlider, 276, 16);
  lv_slider_set_range(w.pctSlider, 0, 100);
  lv_slider_set_value(w.pctSlider, 50, LV_ANIM_OFF);
  lv_obj_add_event_cb(w.pctSlider, onPctSlider, LV_EVENT_VALUE_CHANGED,
                      nullptr);
  lv_obj_add_event_cb(w.pctSlider, onPctSlider, LV_EVENT_RELEASED, nullptr);

  makeLabel(move, "Target", 4, 88);
  w.targetLabel = makeLabel(move, "--", 60, 88, 116);
  makeLabel(move, "Bounds", 180, 88);
  w.boundsLabel = makeLabel(move, "-- .. -- um", 236, 88, 84);
  makeButton(move, "Lower=here", 4, 112, 112, 28, onSetLowerHere);
  makeButton(move, "Upper=here", 120, 112, 112, 28, onSetUpperHere);

  // Stack page
  makeLabel(stack, "Step um", 4, 10);
  w.stackStep = makeSpinStepper(stack, 60, 10, 1, 1000, 5);
  makeButton(stack, "Start", 236, 6, 84, 32, onStackStep);

  makeLabel(stack, "Shots", 4, 58);
  w.stackCount = makeSpinStepper(stack, 60, 58, 1, 999, 50);
  makeButton(stack, "Start", 236, 54, 84, 32, onStackCount);

  makeButton(stack, "Rec", 4, 100, 48, 28, onRecord);
  w.stackLabel = makeLabel(stack, "Stack idle", 60, 104, 100);
  w.stackBar = lv_bar_create(stack);
  lv_obj_set_pos(w.stackBar, 160, 108);
  lv_obj_set_size(w.stackBar, 160, 14);
  lv_bar_set_range(w.stackBar, 0, 100);
  lv_bar_set_value(w.stackBar, 0, LV_ANIM_OFF);

  // Setup page
  makeLabel(setup, "Before", 4, 14);
  w.waitBefore = makeSpinStepper(setup, 64, 10, 0, 60000, 500, 70);
  makeLabel(setup, "After", 4, 54);
  w.waitAfter = makeSpinStepper(setup, 64, 50, 0, 60000, 300, 70);

  makeLabel(setup, "Speed", 4, 96);
  w.speedDropdown = lv_dropdown_create(setup);
  lv_obj_set_pos(w.speedDropdown, 64, 88);
  lv_obj_set_size(w.speedDropdown, 82, 34);
  lv_dropdown_set_options(w.speedDropdown, "slow\nmedium\nfast");
  lv_dropdown_set_selected(w.speedDropdown, 1);
  makeButton(setup, "Apply", 154, 88, 76, 34, onApplySetup);
  makeButton(setup, "Shoot", 236, 88, 84, 34, onShoot);

  // Bottom bar (y 178..240): last reply, connect, stop
  makeLabel(screen, "Rail says:", 4, 186);
  w.lastMsg = makeLabel(screen, "", 72, 186, 160);
  w.connectBtn = makeButton(screen, "Connect", 236, 180, 84, 24, onConnect);
  w.stopBtn = makeButton(screen, "STOP", 4, 210, 316, 30, onStop);
  lv_obj_set_style_bg_color(w.stopBtn, lv_palette_main(LV_PALETTE_RED), 0);

  applyRailState(RailClient::state());
  RailClient::setStateListener(onRailStateTrampoline, nullptr);
  RailClient::setStatusListener(onRailStatusTrampoline, nullptr);

  uiReady = true;
  lv_unlock();
}

} // namespace Ui

void Ui::onRailState(int state) { pushState(state); }

void Ui::onRailStatus(const char *data, size_t len) { pushLine(data, len); }
