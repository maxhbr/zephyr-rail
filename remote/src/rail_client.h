#pragma once

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/kernel.h>

/**
 * @brief BLE central that talks to the rail's PWA GATT service.
 *
 * The rail exposes (see app/src/pwa_service.cpp):
 *  - service  12345634-5678-1234-1234-123456789abc
 *  - command  12345635-...  (write, encrypted)
 *  - status   12345636-...  (notify, encrypted)
 * Commands are ASCII lines such as "rail go_nm 500" or "cam shoot"; the rail
 * answers with "ACK:...", "ERR:..." or a periodic "STATE {json}".
 *
 * The rail only accepts encrypted links (LE Secure Connections pairing), so
 * this client pairs and bonds on first connect; later connects reuse the bond
 * stored in settings.
 */
class RailClient {
public:
  enum class State {
    Off,        ///< Bluetooth is not enabled
    Idle,       ///< Enabled, not looking for a rail
    Scanning,   ///< Looking for a rail advertising "ZephyrRail*"
    Connecting, ///< Connection in progress
    Ready,      ///< Connected, paired, characteristics discovered
  };

  using StateListener = void (*)(State state, void *user);
  using StatusListener = void (*)(const char *status, size_t len, void *user);

  static int init();
  static int startScan();
  static int stopScan();
  static int disconnect();
  static State state() { return state_; }

  /** Seconds left of the current search for a rail; 0 when not searching. */
  static int secondsRemaining();

  /** Negotiated packet size with the rail; 0 when not connected. */
  static uint16_t packetSize();
  static bool isReady() { return state_ == State::Ready; }

  /** Send an ASCII command, e.g. "rail go_nm 500". Needs State::Ready. */
  static int sendCommand(const char *fmt, ...);

  static void setStateListener(StateListener listener, void *user);
  static void setStatusListener(StatusListener listener, void *user);

  // Bluetooth callbacks (public for the C trampolines)
  static void onConnected(struct bt_conn *conn, uint8_t err);
  static void onDisconnected(struct bt_conn *conn, uint8_t reason);
  static void scanTimeoutExpired(struct k_timer *timer);
  static void onScanResult(const struct bt_le_scan_recv_info *info,
                           struct net_buf_simple *buf);
  static uint8_t onDiscover(struct bt_conn *conn,
                            const struct bt_gatt_attr *attr,
                            struct bt_gatt_discover_params *params);
  static uint8_t onNotify(struct bt_conn *conn,
                          struct bt_gatt_subscribe_params *params,
                          const void *data, uint16_t length);
  static void onSecurityChanged(struct bt_conn *conn, bt_security_t level,
                                enum bt_security_err err);

private:
  static void setState(State next);
  static int startDiscovery();
  static void setupWorkHandler(struct k_work *work);
  static int finishSetup(struct bt_conn *conn);

  static inline State state_ = State::Off;
  static inline struct bt_conn *conn_ = nullptr;
  static inline uint16_t cmd_handle_ = 0;
  static inline uint16_t status_handle_ = 0;
  static inline struct bt_gatt_discover_params discover_params_ = {};
  static inline struct bt_gatt_discover_params ccc_discover_params_ = {};
  static inline struct bt_gatt_subscribe_params subscribe_params_ = {};
  static inline StateListener state_listener_ = nullptr;
  static inline void *state_listener_user_ = nullptr;
  static inline StatusListener status_listener_ = nullptr;
  static inline void *status_listener_user_ = nullptr;
  static inline struct k_timer scanTimeout_ = {};
  static inline int64_t scanDeadlineMs_ = 0;
  /** Runs finishSetup once the discovery callback has returned; cancelled
   *  in onDisconnected. */
  static inline struct k_work setup_work_ = {};
};
