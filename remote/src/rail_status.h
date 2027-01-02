#pragma once

#include <cstdint>
#include <optional>

/**
 * @brief Parsed contents of a rail status message.
 *
 * The rail sends "ACK:...", "ERR:..." and "STATE {json}" lines on the status
 * characteristic. Only the STATE message carries structured data; its fields
 * mirror app/web_interface/script.js (parseRailStateMessage).
 */
struct RailStatus {
  enum class Kind { Ack, Error, State, Other };

  Kind kind = Kind::Other;
  char text[256] = {0}; ///< raw line, truncated (for ACK/ERR/other display)

  std::optional<int32_t> position_nm;
  std::optional<int32_t> target_nm;
  std::optional<int32_t> lower_nm;
  std::optional<int32_t> upper_nm;
  std::optional<uint32_t> stack_index;
  std::optional<uint32_t> stack_length;
  bool stack_running = false;
  std::optional<uint32_t> wait_before_ms;
  std::optional<uint32_t> wait_after_ms;
  bool moving = false;
  bool cam_connected = false;

  /// true when the stack reached its last frame
  bool stackComplete() const {
    return stack_index.has_value() && stack_length.has_value() &&
           *stack_index >= *stack_length;
  }

  /// progress 0..100 while a stack runs, otherwise nothing
  std::optional<int> stackPercent() const {
    if (!stack_running || !stack_index.has_value() ||
        !stack_length.has_value() || *stack_length == 0) {
      return std::nullopt;
    }
    uint32_t idx =
        *stack_index >= *stack_length ? *stack_length - 1 : *stack_index;
    return static_cast<int>(((idx + 1) * 100) / *stack_length);
  }
};

/** Parse one status line received from the rail. */
RailStatus parseRailStatus(const char *data, size_t len);

/** Format nanometres as micrometres, e.g. "12.500 µm". */
void formatMicrons(int32_t nm, char *out, size_t out_len);
