#include "ui.h"

#include "rail_link.h"

#include <cstdio>
#include <cstring>
#include <lvgl.h>
#include <lvgl_zephyr.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(ui, CONFIG_LOG_DEFAULT_LEVEL);

namespace {

// The default font has no "µ" glyph, so micrometres are shown as "um".
constexpr const char *kUm = " um";
constexpr size_t kLineMax = 256; // a STATE line is about 210 characters

// A read-only number field: a button that shows the value without leading
// zeros and opens a popup with a spinbox, -/+ buttons and OK/Cancel to
// change it. The value lives here, not in the spinbox.
struct NumberField {
  int32_t value = 0;
  int32_t minimum = 0;
  int32_t maximum = 100;
  int32_t step = 1;
  lv_obj_t *button = nullptr;
  lv_obj_t *popup = nullptr;
  lv_obj_t *spinbox = nullptr;
};

// The user data of the object an event was sent for (set with
// lv_obj_set_user_data). The event's own user data is a different slot:
// it is the pointer given to lv_obj_add_event_cb.
void *objectUserData(lv_event_t *e) {
  return lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(e)));
}

lv_obj_t *makeLabel(lv_obj_t *parent, const char *text, int x, int y, int width,
                    bool wrap);
lv_obj_t *makeButton(lv_obj_t *parent, const char *text, int x, int y, int wid,
                     int hei, lv_event_cb_t cb);

void numberFieldShow(NumberField *field) {
  char text[16];
  snprintf(text, sizeof(text), "%d", static_cast<int>(field->value));
  lv_label_set_text(lv_obj_get_child(field->button, 0), text);
}

void numberFieldClose(NumberField *field) {
  if (field->popup != nullptr) {
    lv_obj_t *closing = field->popup;
    field->popup = nullptr;
    lv_obj_add_flag(closing, LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(closing);
  }
}

void onNumberFieldOk(lv_event_t *e) {
  auto *field = static_cast<NumberField *>(objectUserData(e));
  field->value = lv_spinbox_get_value(field->spinbox);
  numberFieldShow(field);
  numberFieldClose(field);
}

void onNumberFieldCancel(lv_event_t *e) {
  auto *field = static_cast<NumberField *>(objectUserData(e));
  numberFieldClose(field);
}

void onNumberFieldMinus(lv_event_t *e) {
  lv_spinbox_decrement(static_cast<lv_obj_t *>(objectUserData(e)));
}

void onNumberFieldPlus(lv_event_t *e) {
  lv_spinbox_increment(static_cast<lv_obj_t *>(objectUserData(e)));
}

void onNumberFieldOpen(lv_event_t *e) {
  auto *field = static_cast<NumberField *>(objectUserData(e));
  if (field->popup != nullptr) {
    return;
  }

  lv_obj_t *popup = lv_obj_create(lv_screen_active());
  field->popup = popup;
  lv_obj_set_size(popup, 260, 150);
  lv_obj_center(popup);
  lv_obj_set_style_bg_color(popup, lv_color_white(), 0);
  lv_obj_set_style_border_width(popup, 2, 0);
  lv_obj_set_style_radius(popup, 8, 0);
  lv_obj_set_style_pad_all(popup, 8, 0);
  lv_obj_set_scrollbar_mode(popup, LV_SCROLLBAR_MODE_OFF);
  lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *spin = lv_spinbox_create(popup);
  field->spinbox = spin;
  lv_obj_set_pos(spin, 72, 8);
  lv_obj_set_size(spin, 116, 40);
  lv_spinbox_set_digit_format(spin, 5, 0);
  lv_spinbox_set_rollover(spin, false);
  lv_spinbox_set_step(spin, field->step);
  lv_spinbox_set_range(spin, field->minimum, field->maximum);
  lv_spinbox_set_value(spin, field->value);

  lv_obj_t *minus = makeButton(popup, "-", 8, 8, 56, 40, onNumberFieldMinus);
  lv_obj_t *plus = makeButton(popup, "+", 196, 8, 56, 40, onNumberFieldPlus);
  lv_obj_set_user_data(minus, spin);
  lv_obj_set_user_data(plus, spin);

  lv_obj_t *ok = makeButton(popup, "OK", 8, 60, 118, 40, onNumberFieldOk);
  lv_obj_t *cancel =
      makeButton(popup, "Cancel", 134, 60, 118, 40, onNumberFieldCancel);
  lv_obj_set_user_data(ok, field);
  lv_obj_set_user_data(cancel, field);
  lv_obj_set_user_data(spin, field);
}

NumberField *makeNumberField(lv_obj_t *parent, int x, int y, int wid, int hei,
                             int32_t minimum, int32_t maximum, int32_t step,
                             int32_t value) {
  // A fixed pool instead of new: the UI has a handful of fields.
  static NumberField pool[8];
  static int used = 0;
  if (used >= 8) {
    return nullptr;
  }
  NumberField *field = &pool[used++];
  field->minimum = minimum;
  field->maximum = maximum;
  field->step = step;
  field->value = value;
  field->button = makeButton(parent, "", x, y, wid, hei, onNumberFieldOpen);
  lv_obj_set_user_data(field->button, field);
  numberFieldShow(field);
  return field;
}

// The panes, in the order of the back/forward buttons.
enum class Pane { Setup, Move, Check, Stack, Status, Count };
lv_obj_t *paneWidgets[static_cast<int>(Pane::Count)] = {};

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

  lv_obj_t *stepArea;
  lv_obj_t *stepLabel;
  lv_obj_t *pctSlider;
  lv_obj_t *errorLabel;
  lv_obj_t *checkState;
  lv_obj_t *stackPreset;
  NumberField *waitBefore;
  NumberField *waitAfter;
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

const char *stateText(RailLinkState state) {
  switch (state) {
  case RailLinkState::Off:
    return "BT off";
  case RailLinkState::Idle:
    return "No rail";
  case RailLinkState::Scanning:
    return "Searching";
  case RailLinkState::Connecting:
    return "Connecting";
  case RailLinkState::Ready:
    return "Connected";
  }
  return "?";
}

const char *connectButtonText(RailLinkState state) {
  switch (state) {
  case RailLinkState::Idle:
    return "Connect";
  case RailLinkState::Scanning:
    return "Stop";
  case RailLinkState::Ready:
    return "Drop";
  default:
    return "...";
  }
}

// Labels of the connect button: "Connect", "Stop 12s" while searching,
// "..." while connecting and "Drop" when connected.
void refreshConnectButton() {
  RailLinkState state = RailLink::state();
  if (state != RailLinkState::Scanning) {
    setLabel(lv_obj_get_child(w.connectBtn, 0), connectButtonText(state));
    return;
  }
  char text[24];
  snprintf(text, sizeof(text), "Stop %ds", RailLink::secondsRemaining());
  setLabel(lv_obj_get_child(w.connectBtn, 0), text);
}

// Counts down once a second while the remote searches for a rail.
lv_timer_t *countdown = nullptr;
lv_timer_t *statusPoll = nullptr;

// The rail only reports its state when asked (and at each step of a
// stack), so ask once a second while it is connected, to keep the
// position, target and bounds current.
void statusPollTick(lv_timer_t *timer) {
  ARG_UNUSED(timer);
  if (RailLink::state() == RailLinkState::Ready) {
    static int logged = 0;
    if (logged < 3) {
      logged++;
      LOG_INF("packet size with the rail: %u", RailLink::packetSize());
    }
    RailLink::sendCommand("rail status");
  }
}

void countdownTick(lv_timer_t *timer) {
  ARG_UNUSED(timer);
  refreshConnectButton();
  if (RailLink::state() != RailLinkState::Scanning) {
    lv_timer_pause(countdown);
  }
}

// Every control on a pane that talks to the rail is disabled until one is
// connected, except the connect button, which manages the connection.
void setRailControlsEnabled(bool enabled) {
  for (int p = 0; p < static_cast<int>(Pane::Count); p++) {
    lv_obj_t *pane = paneWidgets[p];
    uint32_t count = lv_obj_get_child_count(pane);
    for (uint32_t i = 0; i < count; i++) {
      lv_obj_t *child = lv_obj_get_child(pane, i);
      if (child == w.connectBtn) {
        continue;
      }
      if (lv_obj_check_type(child, &lv_button_class) ||
          lv_obj_check_type(child, &lv_dropdown_class) ||
          lv_obj_check_type(child, &lv_slider_class)) {
        if (enabled) {
          lv_obj_remove_state(child, LV_STATE_DISABLED);
        } else {
          lv_obj_add_state(child, LV_STATE_DISABLED);
        }
      }
    }
  }
}

void refreshCheckReadout();

void applyRailState(RailLinkState state) {
  setLabel(w.statusLabel, stateText(state));
  refreshConnectButton();
  setRailControlsEnabled(state == RailLinkState::Ready);
  if (state == RailLinkState::Scanning) {
    lv_timer_resume(countdown);
  }
  lv_obj_set_style_bg_color(w.statusDot,
                            lv_palette_main(state == RailLinkState::Ready
                                                ? LV_PALETTE_GREEN
                                                : LV_PALETTE_GREY),
                            0);
  if (state == RailLinkState::Ready) {
    RailLink::sendCommand("rail status");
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
    refreshCheckReadout();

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

// RailLink callbacks may run on another thread; LVGL runs in its own
// workqueue. Copy the message here and hand it to a work item.

// Delivers what the Bluetooth thread put into the bridge to LVGL. A
// message that arrives while this runs (the slot is shared) is picked up by
// resubmitting the work item at the end, so no message is left behind.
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

  if (uiReady) {
    lvgl_lock();
    if (hasState) {
      applyRailState(static_cast<RailLinkState>(state));
    }
    if (hasLine) {
      g_status = parseRailStatus(line, len);
      applyRailStatus();
    }
    lvgl_unlock();
  }

  // Something may have arrived meanwhile; deliver it too.
  key = k_spin_lock(&bridge.lock);
  bool again = bridge.hasLine || bridge.hasState;
  k_spin_unlock(&bridge.lock, key);
  if (again) {
    k_work_submit(&bridge.work);
  }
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
                    int width = 0, bool wrap = false) {
  lv_obj_t *label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_pos(label, x, y);
  if (width > 0) {
    lv_obj_set_width(label, width);
  }
  if (wrap) {
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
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
  lv_spinbox_decrement(static_cast<lv_obj_t *>(objectUserData(e)));
}

void onIncrement(lv_event_t *e) {
  lv_spinbox_increment(static_cast<lv_obj_t *>(objectUserData(e)));
}

void onStop(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail stop");
}

void onConnect(lv_event_t *e) {
  ARG_UNUSED(e);
  switch (RailLink::state()) {
  case RailLinkState::Idle:
    RailLink::startScan();
    break;
  case RailLinkState::Scanning:
    RailLink::stopScan();
    break;
  case RailLinkState::Ready:
    RailLink::disconnect();
    break;
  default:
    break;
  }
}

// The jog steps, largest first: the step sizes of the web interface's
// step selection (1 mm down to 1 nm, 100 um selected there as well) and
// five times each of them.
struct JogStep {
  int32_t nm;
  const char *label;
};
constexpr JogStep kJogSteps[] = {
    {10000000, "10 mm"}, {5000000, "5 mm"},  {1000000, "1 mm"},
    {500000, "500 um"},  {100000, "100 um"}, {50000, "50 um"},
    {10000, "10 um"},    {5000, "5 um"},     {1000, "1 um"},
    {500, "500 nm"},     {100, "100 nm"},    {50, "50 nm"},
    {10, "10 nm"},       {5, "5 nm"},        {1, "1 nm"},
};
constexpr int kJogStepCount = sizeof(kJogSteps) / sizeof(kJogSteps[0]);
// The default step: 100 um, as in the web interface. Found by value, so
// the order of the list does not matter.
constexpr int kJogStepDefaultNm = 100000;
constexpr int jogStepDefaultIndex() {
  for (int i = 0; i < kJogStepCount; i++) {
    if (kJogSteps[i].nm == kJogStepDefaultNm) {
      return i;
    }
  }
  return 0;
}
constexpr int kJogStepDefault = jogStepDefaultIndex();

int jogStepIndex = kJogStepDefault;

int32_t jogStepNm() { return kJogSteps[jogStepIndex].nm; }

void jogStepShow() {
  if (w.stepLabel != nullptr) {
    setLabel(w.stepLabel, kJogSteps[jogStepIndex].label);
  }
}

// A swipe of at least this many pixels up or down changes the step.
constexpr int32_t kSwipeMinPx = 20;
int32_t swipeStartY = 0;
bool swipeActive = false;

// The finger's position on the screen.
int32_t pointerY() {
  lv_point_t point;
  lv_indev_get_point(lv_indev_active(), &point);
  return point.y;
}

void onStepPressed(lv_event_t *e) {
  ARG_UNUSED(e);
  swipeStartY = pointerY();
  swipeActive = true;
}

void onStepReleased(lv_event_t *e) {
  if (!swipeActive) {
    return;
  }
  swipeActive = false;
  int32_t dy = pointerY() - swipeStartY;
  if (dy < -kSwipeMinPx && jogStepIndex > 0) {
    jogStepIndex--; // larger step
    jogStepShow();
  } else if (dy > kSwipeMinPx && jogStepIndex + 1 < kJogStepCount) {
    jogStepIndex++; // smaller step
    jogStepShow();
  }
}

// The sliding error: how far the rail's position is from the target of the
// slider, in nanometres. Empty when the bounds or the position are unknown.
std::optional<int32_t> slidingErrorNm() {
  if (!g_status.position_nm.has_value() || !g_status.lower_nm.has_value() ||
      !g_status.upper_nm.has_value()) {
    return std::nullopt;
  }
  int32_t span = *g_status.upper_nm - *g_status.lower_nm;
  int32_t target =
      *g_status.lower_nm + span * lv_slider_get_value(w.pctSlider) / 100;
  return *g_status.position_nm - target;
}

// Shows the error in the big readout, and the slider target and the rail's
// position in the state line.
void refreshCheckReadout() {
  if (w.pctSlider == nullptr) {
    return;
  }
  std::optional<int32_t> error = slidingErrorNm();
  if (!error.has_value()) {
    setLabel(w.errorLabel, "--");
    setLabel(w.checkState, "Waiting for the rail's position and bounds");
    return;
  }
  char number[16];
  char text[64];
  formatMicrons(*error, number, sizeof(number));
  snprintf(text, sizeof(text), "%s%s um", *error >= 0 ? "+" : "", number);
  setLabel(w.errorLabel, text);

  int32_t span = *g_status.upper_nm - *g_status.lower_nm;
  int32_t target =
      *g_status.lower_nm + span * lv_slider_get_value(w.pctSlider) / 100;
  char targetText[16];
  char positionText[16];
  formatMicrons(target, targetText, sizeof(targetText));
  formatMicrons(*g_status.position_nm, positionText, sizeof(positionText));
  snprintf(text, sizeof(text), "Target %s um, position %s um", targetText,
           positionText);
  setLabel(w.checkState, text);
}

void onPctSlider(lv_event_t *e) {
  // Send once when the finger is lifted, so the rail gets one target.
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
    RailLink::sendCommand("rail go_pct %d", lv_slider_get_value(w.pctSlider));
  }
  refreshCheckReadout();
}

void onJogMinus(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail go_nm %d", -jogStepNm());
}

void onJogPlus(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail go_nm %d", jogStepNm());
}

// The stack presets of the web interface, in its order: step sizes in
// nanometres first, then shot counts. Index 2 (2 um) is the default there.
struct StackPreset {
  bool byCount;
  int32_t value; // nanometres for a step size, shots for a count
  const char *label;
};
const StackPreset kStackPresets[] = {
    {false, 10000, "Step size 10 um - 4-5x"},
    {false, 5000, "Step size 5 um"},
    {false, 2000, "Step size 2 um - 10x"},
    {false, 1000, "Step size 1 um - 20-50x"},
    {false, 750, "Step size 0.75 um"},
    {false, 500, "Step size 0.5 um"},
    {false, 200, "Step size 0.2 um"},
    {false, 100, "Step size 0.1 um"},
    {true, 20, "Count 20"},
    {true, 30, "Count 30"},
    {true, 50, "Count 50"},
    {true, 100, "Count 100"},
    {true, 300, "Count 300"},
    {true, 500, "Count 500"},
    {true, 1000, "Count 1000"},
    {true, 2000, "Count 2000"},
};
constexpr int kStackPresetCount =
    sizeof(kStackPresets) / sizeof(kStackPresets[0]);
constexpr int kStackPresetDefault = 2;

// The dropdown lists the labels, one per line, in one string. It is built
// once and the dropdown only keeps a pointer to it.
const char *stackPresetOptions() {
  static char options[512];
  static bool built = false;
  if (!built) {
    size_t used = 0;
    for (int i = 0; i < kStackPresetCount; i++) {
      int n = snprintf(options + used, sizeof(options) - used, "%s%s",
                       i == 0 ? "" : "\n", kStackPresets[i].label);
      if (n < 0 || static_cast<size_t>(n) >= sizeof(options) - used) {
        break;
      }
      used += n;
    }
    built = true;
  }
  return options;
}

// The dropdown positions and sizes its list when it opens, after the
// READY event, so adjustments to the list are deferred to the next LVGL
// tick.
void placeDropdownList(void *data) {
  lv_obj_t *l = static_cast<lv_obj_t *>(data);
  if (l == nullptr || !lv_obj_is_valid(l)) {
    return;
  }
  lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_line_space(l, 0, 0);
  lv_obj_set_style_pad_all(l, 2, 0);
  lv_obj_set_pos(l, 2, 2);
  lv_obj_set_size(l, LV_HOR_RES - 4, LV_VER_RES - 4);
  // The dropdown scrolls the list to the selected option, which would hide
  // the options above it; show the list from its first option instead.
  lv_obj_scroll_to_y(l, 0, LV_ANIM_OFF);
}

// A dropdown's list drawn over the whole screen, from the top, so every
// option is reachable: the list is one label and does not scroll, and the
// options would otherwise be cut off at the bottom of the screen. It
// covers the dropdown and the navigation bar while it is open.
void onDropdownListOverScreen(lv_event_t *e) {
  lv_obj_t *dropdown = static_cast<lv_obj_t *>(lv_event_get_target(e));
  lv_obj_t *list = lv_dropdown_get_list(dropdown);
  if (list == nullptr) {
    return;
  }
  lv_async_call(placeDropdownList, list);
}

// The preset chosen in the roller, as an index into kStackPresets.
int stackPresetIndex = kStackPresetDefault;

void onStackPresetChanged(lv_event_t *e) {
  lv_obj_t *roller = static_cast<lv_obj_t *>(lv_event_get_target(e));
  int16_t selected = lv_roller_get_selected(roller);
  if (selected >= 0 && selected < kStackPresetCount) {
    stackPresetIndex = selected;
  }
}

void onStackStart(lv_event_t *e) {
  ARG_UNUSED(e);
  const StackPreset &preset = kStackPresets[stackPresetIndex];
  if (preset.byCount) {
    RailLink::sendCommand("rail stack_count %d",
                          static_cast<int>(preset.value));
  } else {
    RailLink::sendCommand("rail stack_nm %d", static_cast<int>(preset.value));
  }
}

void onSetLowerHere(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail lower");
}

void onSetUpperHere(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail upper");
}

void onApplySetup(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("rail wait_before %d",
                        static_cast<int>(w.waitBefore->value));
  RailLink::sendCommand("rail wait_after %d",
                        static_cast<int>(w.waitAfter->value));
  static const char *presets[] = {"slow", "medium", "fast"};
  uint32_t speed = lv_dropdown_get_selected(w.speedDropdown);
  RailLink::sendCommand("rail set_speed %s", presets[speed < 3 ? speed : 1]);
}

void onShoot(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("cam shoot");
}

void onRecord(lv_event_t *e) {
  ARG_UNUSED(e);
  RailLink::sendCommand("cam record");
}

// RailLink invokes these from its own thread.
void onRailStateTrampoline(RailLinkState state, void *user) {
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

namespace {

// --- panes ------------------------------------------------------------------
// Order is the order of the back/forward buttons.

const char *paneNames[] = {"Setup", "Move", "Check", "Stack", "Status"};
Pane currentPane = Pane::Setup;
lv_obj_t *paneTitle = nullptr;
lv_obj_t *picker = nullptr;

// The button matrix only stores a pointer to its map, so the map must
// outlive the widget: one button per row, ending with an empty string.
const char *const *paneMap() {
  static const char *map[2 * static_cast<int>(Pane::Count) + 1];
  static bool built = false;
  if (!built) {
    for (int i = 0; i < static_cast<int>(Pane::Count); i++) {
      map[2 * i] = paneNames[i];
      map[2 * i + 1] = "\n";
    }
    map[2 * static_cast<int>(Pane::Count)] = "";
    built = true;
  }
  return map;
}

void showPane(Pane pane) {
  if (pane < Pane::Setup || pane >= Pane::Count) {
    return;
  }
  currentPane = pane;
  for (int i = 0; i < static_cast<int>(Pane::Count); i++) {
    lv_obj_add_flag(paneWidgets[i], LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_remove_flag(paneWidgets[static_cast<int>(pane)], LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(lv_obj_get_child(paneTitle, 0),
                    paneNames[static_cast<int>(pane)]);
}

void onPaneBack(lv_event_t *e) {
  ARG_UNUSED(e);
  int i = static_cast<int>(currentPane);
  showPane(static_cast<Pane>(i > 0 ? i - 1 : 0));
}

void onPaneForward(lv_event_t *e) {
  ARG_UNUSED(e);
  int i = static_cast<int>(currentPane);
  if (i + 1 < static_cast<int>(Pane::Count)) {
    showPane(static_cast<Pane>(i + 1));
  }
}

// The picker is closed from inside an event callback of one of its own
// buttons, so it must not be deleted at once: LVGL is still working on
// the button. Defer the deletion to the next LVGL tick.
void closePicker() {
  if (picker != nullptr) {
    lv_obj_t *closing = picker;
    picker = nullptr;
    lv_obj_add_flag(closing, LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(closing);
  }
}

void onPanePicked(lv_event_t *e) {
  uint32_t id = *static_cast<uint32_t *>(lv_event_get_param(e));
  closePicker();
  showPane(static_cast<Pane>(id));
}

void onPaneTitle(lv_event_t *e) {
  ARG_UNUSED(e);
  if (picker != nullptr) {
    return;
  }

  // A modal box with one button per pane.
  picker = lv_obj_create(lv_screen_active());
  lv_obj_set_size(picker, 200, 200);
  lv_obj_center(picker);
  lv_obj_set_style_bg_color(picker, lv_color_white(), 0);
  lv_obj_set_style_border_width(picker, 2, 0);
  lv_obj_set_style_radius(picker, 8, 0);
  lv_obj_set_style_pad_all(picker, 8, 0);
  lv_obj_set_scrollbar_mode(picker, LV_SCROLLBAR_MODE_OFF);
  lv_obj_clear_flag(picker, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *title = makeLabel(picker, "Go to", 0, 0);
  lv_obj_center(title);

  lv_obj_t *buttons = lv_buttonmatrix_create(picker);
  lv_obj_set_size(buttons, 184, 150);
  lv_obj_align(buttons, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_buttonmatrix_set_map(buttons, paneMap());
  lv_obj_add_event_cb(buttons, onPanePicked, LV_EVENT_VALUE_CHANGED, nullptr);

  // Closing the picker by tapping outside it is not possible with a plain
  // object, so any pane button also closes it (see onPanePicked); tapping
  // the title again reopens it.
}

// --- pane contents -----------------------------------------------------------

void buildSetupPane(lv_obj_t *pane) {
  makeLabel(pane, "Wait before shot", 4, 14);
  w.waitBefore = makeNumberField(pane, 160, 6, 156, 36, 0, 60000, 100, 500);
  makeLabel(pane, "Wait after shot", 4, 62);
  w.waitAfter = makeNumberField(pane, 160, 54, 156, 36, 0, 60000, 100, 300);

  makeLabel(pane, "Speed", 4, 108);
  w.speedDropdown = lv_dropdown_create(pane);
  lv_obj_set_pos(w.speedDropdown, 130, 100);
  lv_obj_set_size(w.speedDropdown, 90, 36);
  lv_dropdown_set_options(w.speedDropdown, "slow\nmedium\nfast");
  lv_dropdown_set_selected(w.speedDropdown, 1);

  makeButton(pane, "Apply waits + speed", 4, 140, 200, 28, onApplySetup);
  w.connectBtn = makeButton(pane, "Connect", 212, 140, 104, 28, onConnect);
}

// Two rows: above "<<", the step size, ">>" with large move buttons in a
// 3:2:3 split; below "Set lower" and "Set upper".
void buildMovePane(lv_obj_t *pane) {
  constexpr int gap = 6;
  constexpr int moveW = 120;
  constexpr int stepW = 312 - 2 * moveW - 2 * gap; // 60
  constexpr int topY = 8;
  constexpr int topH = 84;

  makeButton(pane, "<<", 4, topY, moveW, topH, onJogMinus);

  // The step size: swipe up for a larger step, down for a smaller one.
  w.stepArea = lv_obj_create(pane);
  lv_obj_set_pos(w.stepArea, 4 + moveW + gap, topY);
  lv_obj_set_size(w.stepArea, stepW, topH);
  lv_obj_set_style_bg_color(w.stepArea, lv_palette_main(LV_PALETTE_BLUE), 0);
  lv_obj_set_style_radius(w.stepArea, 8, 0);
  lv_obj_set_style_border_width(w.stepArea, 0, 0);
  lv_obj_set_scrollbar_mode(w.stepArea, LV_SCROLLBAR_MODE_OFF);
  lv_obj_clear_flag(w.stepArea, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(w.stepArea, onStepPressed, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(w.stepArea, onStepReleased, LV_EVENT_RELEASED, nullptr);
  w.stepLabel = makeLabel(w.stepArea, "", 0, 0, stepW, false);
  lv_label_set_text(w.stepLabel, kJogSteps[jogStepIndex].label);
  lv_obj_set_style_text_font(w.stepLabel, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(w.stepLabel, lv_color_white(), 0);
  lv_obj_set_style_text_align(w.stepLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(w.stepLabel);

  makeButton(pane, ">>", 4 + moveW + gap + stepW + gap, topY, moveW, topH,
             onJogPlus);

  constexpr int bottomY = topY + topH + 12;
  constexpr int bottomH = 60;
  makeButton(pane, "Set lower", 4, bottomY, 152, bottomH, onSetLowerHere);
  makeButton(pane, "Set upper", 164, bottomY, 152, bottomH, onSetUpperHere);
}

void buildCheckPane(lv_obj_t *pane) {
  // The sliding error, the distance between the rail's position and the
  // slider's target, in a big readout.
  w.errorLabel = makeLabel(pane, "--", 4, 4, 312);
  lv_obj_set_style_text_font(w.errorLabel, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_align(w.errorLabel, LV_TEXT_ALIGN_CENTER, 0);

  // A wide, tall slider: easy to grab with a finger.
  w.pctSlider = lv_slider_create(pane);
  lv_obj_set_pos(w.pctSlider, 16, 56);
  lv_obj_set_size(w.pctSlider, 288, 36);
  lv_slider_set_range(w.pctSlider, 0, 100);
  lv_slider_set_value(w.pctSlider, 50, LV_ANIM_OFF);
  lv_obj_set_style_min_height(w.pctSlider, 36, LV_PART_KNOB);
  lv_obj_set_style_width(w.pctSlider, 28, LV_PART_KNOB);
  lv_obj_add_event_cb(w.pctSlider, onPctSlider, LV_EVENT_VALUE_CHANGED,
                      nullptr);
  lv_obj_add_event_cb(w.pctSlider, onPctSlider, LV_EVENT_RELEASED, nullptr);
  makeLabel(pane, "0%", 4, 100, 40);
  lv_obj_t *max = makeLabel(pane, "100%", 276, 100, 40);
  lv_obj_set_style_text_align(max, LV_TEXT_ALIGN_RIGHT, 0);

  // The state: the slider's target and the rail's position.
  w.checkState = makeLabel(pane, "", 4, 150, 312);
  lv_obj_set_style_text_align(w.checkState, LV_TEXT_ALIGN_CENTER, 0);
}

// Two columns in a 2:1 ratio: the preset roller on the left, a big Start
// button and the stack status on the right.
void buildStackPane(lv_obj_t *pane) {
  constexpr int leftW = 204;
  constexpr int rightX = leftW + 12;
  constexpr int rightW = 312 - rightX;

  // The roller: scroll through the presets; the one in the middle is chosen.
  w.stackPreset = lv_roller_create(pane);
  lv_obj_set_pos(w.stackPreset, 4, 4);
  lv_obj_set_size(w.stackPreset, leftW, 168);
  lv_roller_set_options(w.stackPreset, stackPresetOptions(),
                        LV_ROLLER_MODE_NORMAL);
  lv_roller_set_selected(w.stackPreset, kStackPresetDefault, LV_ANIM_OFF);
  lv_roller_set_visible_row_count(w.stackPreset, 7);
  lv_obj_add_event_cb(w.stackPreset, onStackPresetChanged,
                      LV_EVENT_VALUE_CHANGED, nullptr);

  makeButton(pane, "Start stack", rightX, 4, rightW, 72, onStackStart);

  w.stackLabel = makeLabel(pane, "Stack idle", rightX, 88, rightW, true);
  w.stackBar = lv_bar_create(pane);
  lv_obj_set_pos(w.stackBar, rightX, 136);
  lv_obj_set_size(w.stackBar, rightW, 16);
  lv_bar_set_range(w.stackBar, 0, 100);
  lv_bar_set_value(w.stackBar, 0, LV_ANIM_OFF);
}

void buildStatusPane(lv_obj_t *pane) {
  makeLabel(pane, "Rail says", 4, 8);
  w.lastMsg = makeLabel(pane, "", 4, 34, 312, true);
  makeButton(pane, "Camera shoot", 4, 70, 152, 36, onShoot);
  makeButton(pane, "Camera record", 164, 70, 152, 36, onRecord);

  w.stopBtn = makeButton(pane, "STOP", 4, 126, 312, 44, onStop);
  lv_obj_set_style_bg_color(w.stopBtn, lv_palette_main(LV_PALETTE_RED), 0);
}

} // namespace

void init() {
  lvgl_lock();
  if (uiReady) {
    lvgl_unlock();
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

  // Navigation bar (y 28..64): back, current pane, forward
  makeButton(screen, "<", 0, 30, 64, 32, onPaneBack);
  paneTitle = makeButton(screen, paneNames[static_cast<int>(Pane::Setup)], 68,
                         30, 184, 32, onPaneTitle);
  makeButton(screen, ">", 256, 30, 64, 32, onPaneForward);

  // Panes (y 64..240), one visible at a time
  for (int i = 0; i < static_cast<int>(Pane::Count); i++) {
    lv_obj_t *pane = lv_obj_create(screen);
    lv_obj_set_pos(pane, 0, 64);
    lv_obj_set_size(pane, 320, 176);
    lv_obj_set_style_pad_all(pane, 0, 0);
    lv_obj_set_style_border_width(pane, 0, 0);
    lv_obj_set_style_bg_opa(pane, LV_OPA_TRANSP, 0);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(pane, LV_OBJ_FLAG_SCROLLABLE);
    paneWidgets[i] = pane;
  }
  buildSetupPane(paneWidgets[static_cast<int>(Pane::Setup)]);
  buildMovePane(paneWidgets[static_cast<int>(Pane::Move)]);
  buildCheckPane(paneWidgets[static_cast<int>(Pane::Check)]);
  buildStackPane(paneWidgets[static_cast<int>(Pane::Stack)]);
  buildStatusPane(paneWidgets[static_cast<int>(Pane::Status)]);
  showPane(Pane::Setup);

  countdown = lv_timer_create(countdownTick, 1000, nullptr);
  lv_timer_pause(countdown);
  statusPoll = lv_timer_create(statusPollTick, 1000, nullptr);

  applyRailState(RailLink::state());
  RailLink::setStateListener(onRailStateTrampoline, nullptr);
  RailLink::setStatusListener(onRailStatusTrampoline, nullptr);

  uiReady = true;
  lvgl_unlock();
}

} // namespace Ui

void Ui::onRailState(int state) { pushState(state); }

void Ui::onRailStatus(const char *data, size_t len) { pushLine(data, len); }
