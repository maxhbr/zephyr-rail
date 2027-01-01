#include "rail_status.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

bool startsWith(const char *s, size_t len, const char *prefix) {
  size_t n = strlen(prefix);
  return len >= n && memcmp(s, prefix, n) == 0;
}

/** Find "key":<number> or "key":true/false in a flat JSON object. */
bool findNumber(const char *json, const char *key, double *out) {
  char pattern[40];
  snprintf(pattern, sizeof(pattern), "\"%s\":", key);
  const char *p = strstr(json, pattern);
  if (p == nullptr) {
    return false;
  }
  p += strlen(pattern);
  if (strncmp(p, "true", 4) == 0) {
    *out = 1;
    return true;
  }
  if (strncmp(p, "false", 5) == 0) {
    *out = 0;
    return true;
  }
  char *end = nullptr;
  double v = strtod(p, &end);
  if (end == p) {
    return false;
  }
  *out = v;
  return true;
}

std::optional<int32_t> intField(const char *json, const char *key) {
  double v;
  if (!findNumber(json, key, &v)) {
    return std::nullopt;
  }
  return static_cast<int32_t>(v);
}

std::optional<uint32_t> uintField(const char *json, const char *key) {
  double v;
  if (!findNumber(json, key, &v) || v < 0) {
    return std::nullopt;
  }
  return static_cast<uint32_t>(v);
}

bool boolField(const char *json, const char *key, bool fallback = false) {
  double v;
  return findNumber(json, key, &v) ? v != 0 : fallback;
}

} // namespace

RailStatus parseRailStatus(const char *data, size_t len) {
  RailStatus s;
  size_t copy = len < sizeof(s.text) - 1 ? len : sizeof(s.text) - 1;
  memcpy(s.text, data, copy);
  s.text[copy] = '\0';

  if (startsWith(data, len, "ACK:")) {
    s.kind = RailStatus::Kind::Ack;
    return s;
  }
  if (startsWith(data, len, "ERR:")) {
    s.kind = RailStatus::Kind::Error;
    return s;
  }
  if (!startsWith(data, len, "STATE")) {
    s.kind = RailStatus::Kind::Other;
    return s;
  }
  s.kind = RailStatus::Kind::State;

  const char *json = strchr(s.text, '{');
  if (json == nullptr) {
    return s;
  }
  s.position_nm = intField(json, "position_nm");
  s.target_nm = intField(json, "target_nm");
  s.lower_nm = intField(json, "lower_nm");
  s.upper_nm = intField(json, "upper_nm");
  s.stack_index = uintField(json, "stack_index");
  s.stack_length = uintField(json, "stack_length");
  s.wait_before_ms = uintField(json, "wait_before_ms");
  s.wait_after_ms = uintField(json, "wait_after_ms");
  bool running = boolField(json, "stack_running");
  s.moving = boolField(json, "moving");
  s.cam_connected = boolField(json, "cam_connected");
  // Like the PWA: a stack that reached its last frame counts as finished.
  s.stack_running = s.stackComplete() ? false : running;
  return s;
}

void formatMicrons(int32_t nm, char *out, size_t out_len) {
  int32_t neg = nm < 0 ? -1 : 1;
  uint32_t abs = static_cast<uint32_t>(nm < 0 ? -nm : nm);
  snprintf(out, out_len, "%s%lu.%03lu", neg < 0 ? "-" : "",
           static_cast<unsigned long>(abs / 1000),
           static_cast<unsigned long>(abs % 1000));
}
