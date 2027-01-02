#include "rail_link.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

LOG_MODULE_REGISTER(rail_link_sim, CONFIG_LOG_DEFAULT_LEVEL);

// Simulated rail: answers commands with the same lines the rail firmware
// sends (see app/src/pwa_service.cpp) and animates a simple model of the
// rail so the UI has something to show on the host. Built for native_sim.

namespace {

constexpr int32_t kTravelNm = 100000; // 100 mm of rail
constexpr int32_t kSpeedNmPerTick = 2000;
constexpr int32_t kDefaultLowerNm = 5000;
constexpr int32_t kDefaultUpperNm = 95000;

struct SimRail {
  RailLinkState state = RailLinkState::Idle;

  int32_t position_nm = 20000;
  int32_t target_nm = 20000;
  int32_t lower_nm = kDefaultLowerNm;
  int32_t upper_nm = kDefaultUpperNm;
  int32_t step_nm = 5000;
  bool moving = false;

  bool stack_running = false;
  uint32_t stack_index = 0;
  uint32_t stack_length = 0;
  uint32_t wait_before_ms = 500;
  uint32_t wait_after_ms = 300;
  bool cam_connected = true;
};

SimRail rail;
int64_t scanStartedMs = 0;
struct k_timer tick;
struct k_work tickWork;

RailLink::StateListener stateListener = nullptr;
void *stateListenerUser = nullptr;
RailLink::StatusListener statusListener = nullptr;
void *statusListenerUser = nullptr;

void setState(RailLinkState next) {
  if (rail.state == next) {
    return;
  }
  rail.state = next;
  if (stateListener != nullptr) {
    stateListener(next, stateListenerUser);
  }
}

void notify(const char *text) {
  if (rail.state == RailLinkState::Ready && statusListener != nullptr) {
    statusListener(text, strlen(text), statusListenerUser);
  }
}

void notifyState() {
  char line[256];
  snprintf(line, sizeof(line),
           "STATE {\"position_nm\":%d,\"target_nm\":%d,\"lower_nm\":%d,"
           "\"upper_nm\":%d,\"stack_index\":%u,\"stack_length\":%u,"
           "\"stack_running\":%s,\"wait_before_ms\":%u,\"wait_after_ms\":%u,"
           "\"moving\":%s,\"cam_connected\":%s}",
           rail.position_nm, rail.target_nm, rail.lower_nm, rail.upper_nm,
           rail.stack_index, rail.stack_length,
           rail.stack_running ? "true" : "false", rail.wait_before_ms,
           rail.wait_after_ms, rail.moving ? "true" : "false",
           rail.cam_connected ? "true" : "false");
  notify(line);
}

void startMoveTo(int32_t target_nm) {
  if (target_nm < 0) {
    target_nm = 0;
  }
  if (target_nm > kTravelNm) {
    target_nm = kTravelNm;
  }
  rail.target_nm = target_nm;
  rail.moving = rail.target_nm != rail.position_nm;
}

void startStack(uint32_t length, int32_t step_nm) {
  rail.stack_length = length;
  rail.stack_index = 0;
  rail.step_nm = step_nm;
  rail.stack_running = length > 0;
  startMoveTo(rail.lower_nm);
}

void handleRail(const char *sub) {
  char ack[96];
  sub += strspn(sub, " ");
  char *end = nullptr;
  long value = strtol(sub, &end, 10);

  if (strncasecmp(sub, "go_nm", 5) == 0) {
    startMoveTo(rail.position_nm + static_cast<int32_t>(value));
    snprintf(ack, sizeof(ack), "ACK:rail go_nm %d", static_cast<int>(value));
  } else if (strncasecmp(sub, "go_to", 5) == 0) {
    startMoveTo(static_cast<int32_t>(value) * 1000);
    snprintf(ack, sizeof(ack), "ACK:rail go_to %d",
             static_cast<int>(value * 1000));
  } else if (strncasecmp(sub, "go_pct", 6) == 0) {
    if (value < 0 || value > 100) {
      notify("ERR:RAIL_GO_PCT_INVALID_RANGE");
      return;
    }
    int32_t span = rail.upper_nm - rail.lower_nm;
    startMoveTo(rail.lower_nm + static_cast<int32_t>(value) * span / 100);
    snprintf(ack, sizeof(ack), "ACK:rail go_pct %d", static_cast<int>(value));
  } else if (strncasecmp(sub, "lower", 5) == 0) {
    if (*end == '\\0' || end == sub) {
      rail.lower_nm = rail.position_nm;
      snprintf(ack, sizeof(ack), "ACK:rail lower");
    } else {
      rail.lower_nm = static_cast<int32_t>(value) * 1000;
      snprintf(ack, sizeof(ack), "ACK:rail lower %d",
               static_cast<int>(value * 1000));
    }
  } else if (strncasecmp(sub, "upper", 5) == 0) {
    if (*end == '\\0' || end == sub) {
      rail.upper_nm = rail.position_nm;
      snprintf(ack, sizeof(ack), "ACK:rail upper");
    } else {
      rail.upper_nm = static_cast<int32_t>(value) * 1000;
      snprintf(ack, sizeof(ack), "ACK:rail upper %d",
               static_cast<int>(value * 1000));
    }
  } else if (strncasecmp(sub, "wait_before", 11) == 0) {
    rail.wait_before_ms = static_cast<uint32_t>(value);
    snprintf(ack, sizeof(ack), "ACK:rail wait_before %u", rail.wait_before_ms);
  } else if (strncasecmp(sub, "wait_after", 10) == 0) {
    rail.wait_after_ms = static_cast<uint32_t>(value);
    snprintf(ack, sizeof(ack), "ACK:rail wait_after %u", rail.wait_after_ms);
  } else if (strncasecmp(sub, "set_speed", 9) == 0) {
    snprintf(ack, sizeof(ack), "ACK:rail set_speed %d",
             strcasestr(sub, "fast")   ? 3
             : strcasestr(sub, "slow") ? 1
                                       : 2);
  } else if (strncasecmp(sub, "set_rpm", 7) == 0) {
    snprintf(ack, sizeof(ack), "ACK:rail set_rpm %ld", value < 1 ? 1 : value);
  } else if (strncasecmp(sub, "stack_nm", 8) == 0) {
    int32_t step = end == sub ? 1000 : static_cast<int32_t>(value);
    uint32_t shots =
        static_cast<uint32_t>((rail.upper_nm - rail.lower_nm) / step) + 2;
    startStack(shots, step);
    snprintf(ack, sizeof(ack), "ACK:rail stack_nm %d", step);
  } else if (strncasecmp(sub, "stack_count", 11) == 0) {
    uint32_t length =
        end == sub ? 100 : static_cast<uint32_t>(value < 1 ? 1 : value);
    int32_t step = (rail.upper_nm - rail.lower_nm) /
                   static_cast<int32_t>(length ? length : 1);
    startStack(length, step);
    snprintf(ack, sizeof(ack), "ACK:rail stack_count %u", length);
  } else if (strncasecmp(sub, "status", 6) == 0) {
    notifyState();
    snprintf(ack, sizeof(ack), "ACK:rail status");
  } else if (strncasecmp(sub, "stop", 4) == 0) {
    rail.moving = false;
    rail.stack_running = false;
    rail.target_nm = rail.position_nm;
    snprintf(ack, sizeof(ack), "ACK:rail stop");
  } else if (strncasecmp(sub, "disable", 7) == 0) {
    snprintf(ack, sizeof(ack), "ACK:rail disable");
  } else {
    notify("ERR:UNKNOWN_CMD:rail");
    return;
  }
  notify(ack);
}

void handleCam(const char *sub) {
  sub += strspn(sub, " ");
  if (strncasecmp(sub, "shoot", 5) == 0) {
    notify("ACK:cam shoot");
  } else if (strncasecmp(sub, "record", 6) == 0) {
    notify("ACK:cam record");
  } else {
    notify("ERR:UNKNOWN_CMD:cam");
  }
}

void tickHandler(struct k_work *work) {
  ARG_UNUSED(work);
  if (rail.state != RailLinkState::Ready) {
    return;
  }

  if (rail.moving) {
    int32_t delta = rail.target_nm - rail.position_nm;
    if (delta > kSpeedNmPerTick) {
      rail.position_nm += kSpeedNmPerTick;
    } else if (delta < -kSpeedNmPerTick) {
      rail.position_nm -= kSpeedNmPerTick;
    } else {
      rail.position_nm = rail.target_nm;
      rail.moving = false;
    }
    notifyState();
    return;
  }

  if (rail.stack_running) {
    // Each frame: wait, shoot, step towards the upper bound.
    if (rail.stack_index + 1 >= rail.stack_length) {
      rail.stack_running = false;
      rail.stack_index = rail.stack_length - 1;
      notifyState();
      return;
    }
    rail.stack_index++;
    int32_t next =
        rail.lower_nm + static_cast<int32_t>(rail.stack_index) * rail.step_nm;
    startMoveTo(next > rail.upper_nm ? rail.upper_nm : next);
    notifyState();
  }
}

void tickExpired(struct k_timer *timer) {
  ARG_UNUSED(timer);
  k_work_submit(&tickWork);
}

} // namespace

namespace RailLink {

int init() {
  k_work_init(&tickWork, tickHandler);
  k_timer_init(&tick, tickExpired, nullptr);
  return 0;
}

RailLinkState state() { return rail.state; }

int startScan() {
  if (rail.state != RailLinkState::Idle && rail.state != RailLinkState::Off) {
    return -EALREADY;
  }
  setState(RailLinkState::Scanning);
  scanStartedMs = k_uptime_get();
  // A moment later the "rail" is found and connected.
  k_sleep(K_MSEC(300));
  setState(RailLinkState::Connecting);
  k_sleep(K_MSEC(200));
  setState(RailLinkState::Ready);
  k_timer_start(&tick, K_MSEC(400), K_MSEC(400));
  notifyState();
  return 0;
}

int secondsRemaining() {
  if (rail.state != RailLinkState::Scanning) {
    return 0;
  }
  int64_t elapsed = k_uptime_get() - scanStartedMs;
  int64_t leftMs = 1000 * CONFIG_REMOTE_SCAN_TIMEOUT_S - elapsed;
  return leftMs > 0 ? static_cast<int>((leftMs + 999) / 1000) : 1;
}

uint16_t packetSize() { return rail.state == RailLinkState::Ready ? 247 : 0; }

int stopScan() {
  if (rail.state == RailLinkState::Scanning) {
    setState(RailLinkState::Idle);
  }
  return 0;
}

int disconnect() {
  if (rail.state == RailLinkState::Ready) {
    k_timer_stop(&tick);
    rail.moving = false;
    rail.stack_running = false;
    setState(RailLinkState::Idle);
  }
  return 0;
}

int sendCommand(const char *fmt, ...) {
  if (rail.state != RailLinkState::Ready) {
    return -ENOTCONN;
  }
  char cmd[128];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(cmd, sizeof(cmd), fmt, args);
  va_end(args);
  if (n < 0 || n >= static_cast<int>(sizeof(cmd))) {
    return -EMSGSIZE;
  }
  LOG_INF("sim: $ %s", cmd);

  if (strncasecmp(cmd, "rail ", 5) == 0) {
    handleRail(cmd + 5);
  } else if (strncasecmp(cmd, "cam ", 4) == 0) {
    handleCam(cmd + 4);
  } else {
    char err[64];
    snprintf(err, sizeof(err), "ERR:UNKNOWN_CMD:%s", cmd);
    notify(err);
  }
  return 0;
}

void setStateListener(StateListener listener, void *user) {
  stateListener = listener;
  stateListenerUser = user;
}

void setStatusListener(StatusListener listener, void *user) {
  statusListener = listener;
  statusListenerUser = user;
}

} // namespace RailLink
