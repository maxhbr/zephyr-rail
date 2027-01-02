#pragma once

#include <cstddef>
#include <cstdint>

/**
 * @brief The rail as seen by the user interface.
 *
 * The UI talks to the rail only through this namespace. The ESP32-S3-BOX-3
 * build backs it with the Bluetooth central (RailClient), the native_sim
 * build with an in-process fake rail, so the UI can be exercised on a host.
 *
 * Link state as understood by the UI.
 */
enum class RailLinkState {
  Off,        ///< no link available at all
  Idle,       ///< link up, no rail connected
  Scanning,   ///< looking for a rail
  Connecting, ///< rail found, link being established
  Ready,      ///< connected, commands can be sent
};

namespace RailLink {

using StateListener = void (*)(RailLinkState state, void *user);
using StatusListener = void (*)(const char *status, size_t len, void *user);

/** Bring the link up. Called once before the UI starts. */
int init();

/** Current link state. */
RailLinkState state();

/** Look for a rail. No-op unless the state is Idle. */
int startScan();

/** Seconds left of the current search for a rail; 0 when not searching. */
int secondsRemaining();

/** Negotiated Bluetooth packet size with the rail; 0 when not connected. */
uint16_t packetSize();

/** Stop looking for a rail. No-op unless the state is Scanning. */
int stopScan();

/** Drop the connection to the rail. No-op unless the state is Ready. */
int disconnect();

/** Send one ASCII command line to the rail, e.g. "rail go_nm 500". */
int sendCommand(const char *fmt, ...);

void setStateListener(StateListener listener, void *user);
void setStatusListener(StatusListener listener, void *user);

} // namespace RailLink
