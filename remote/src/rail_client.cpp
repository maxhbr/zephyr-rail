#include "rail_client.h"

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

LOG_MODULE_REGISTER(rail_client, CONFIG_LOG_DEFAULT_LEVEL);

namespace {

// Custom UUIDs of the rail's PWA service (see app/src/pwa_service.cpp)
#define RAIL_SERVICE_UUID                                                      \
  BT_UUID_128_ENCODE(0x12345634, 0x5678, 0x1234, 0x1234, 0x123456789abc)
#define RAIL_CMD_UUID                                                          \
  BT_UUID_128_ENCODE(0x12345635, 0x5678, 0x1234, 0x1234, 0x123456789abc)
#define RAIL_STATUS_UUID                                                       \
  BT_UUID_128_ENCODE(0x12345636, 0x5678, 0x1234, 0x1234, 0x123456789abc)

#define RAIL_UUID_128(name, encoded)                                           \
  static struct bt_uuid_128 name = {                                           \
      .uuid = {.type = BT_UUID_TYPE_128},                                      \
      .val = {encoded},                                                        \
  }

RAIL_UUID_128(rail_service_uuid, RAIL_SERVICE_UUID);
RAIL_UUID_128(rail_cmd_uuid, RAIL_CMD_UUID);
RAIL_UUID_128(rail_status_uuid, RAIL_STATUS_UUID);

constexpr uint16_t kHandleMax = 0xffff;
constexpr size_t kCmdMaxLen = 128;
constexpr char kRailNamePrefix[] = "ZephyrRail";

bool isCentral(struct bt_conn *conn) {
  struct bt_conn_info info;
  if (bt_conn_get_info(conn, &info) != 0) {
    return false;
  }
  return info.role == BT_CONN_ROLE_CENTRAL;
}

// The rail puts its complete name ("ZephyrRail...") into the scan response, not
// into the advertising data, so both have to be inspected.
bool advertisementNamesRail(struct net_buf_simple *ad, const char **name,
                            size_t *nameLen) {
  *name = nullptr;
  auto visit = [](struct bt_data *data, void *user) -> bool {
    auto **hit = static_cast<const char **>(user);
    if (data->type == BT_DATA_NAME_COMPLETE) {
      *hit = data->data_len > 0 ? reinterpret_cast<const char *>(data->data)
                                : nullptr;
      return false;
    }
    return true;
  };
  bt_data_parse(ad, visit, name);
  if (*name == nullptr) {
    return false;
  }
  *nameLen = strlen(kRailNamePrefix);
  return strncasecmp(*name, kRailNamePrefix, *nameLen) == 0;
}

// Connectable advertisers seen during the current scan, keyed by address.
// A legacy scan response does not say whether its advertiser is
// connectable, so the connectable ones are remembered from their
// advertising packets and the rail is connected to on the scan response
// that carries its name.
constexpr int kMaxSeen = 8;
struct SeenEntry {
  bt_addr_le_t addr;
  bool connectable;
  int64_t loggedAt;
};
SeenEntry seen[kMaxSeen] = {};

bool sameAddr(const bt_addr_le_t *a, const bt_addr_le_t *b) {
  return a->type == b->type &&
         memcmp(a->a.val, b->a.val, sizeof(a->a.val)) == 0;
}

int findSeen(const bt_addr_le_t *addr) {
  for (int i = 0; i < kMaxSeen; i++) {
    if (seen[i].loggedAt != 0 && sameAddr(&seen[i].addr, addr)) {
      return i;
    }
  }
  return -1;
}

// Slot for an address, reusing its entry or the oldest one when full.
int slotFor(const bt_addr_le_t *addr) {
  int found = findSeen(addr);
  if (found >= 0) {
    return found;
  }
  int oldest = 0;
  for (int i = 0; i < kMaxSeen; i++) {
    if (seen[i].loggedAt == 0) {
      return i;
    }
    if (seen[i].loggedAt < seen[oldest].loggedAt) {
      oldest = i;
    }
  }
  return oldest;
}

const char *addrStr(const bt_addr_le_t *addr) {
  static char buf[BT_ADDR_LE_STR_LEN];
  bt_addr_le_to_str(addr, buf, sizeof(buf));
  return buf;
}

void forgetSeen() {
  for (int i = 0; i < kMaxSeen; i++) {
    seen[i].loggedAt = 0;
    seen[i].connectable = false;
  }
}

// Remember the address and say whether it was logged in the last 10 s;
// otherwise stamp it, so each device is logged once per 10 s.
bool logOnce(const bt_addr_le_t *addr, bool connectable, bool hasName) {
  int slot = slotFor(addr);
  int64_t now = k_uptime_get();
  seen[slot].addr = *addr;
  if (connectable) {
    seen[slot].connectable = true;
  }
  bool recent = seen[slot].loggedAt != 0 && now - seen[slot].loggedAt < 10000;
  if (!recent && (hasName || connectable)) {
    seen[slot].loggedAt = now;
  }
  return recent;
}

bool wasConnectable(const bt_addr_le_t *addr) {
  int slot = findSeen(addr);
  return slot >= 0 && seen[slot].connectable;
}

void scanRecv(const struct bt_le_scan_recv_info *info,
              struct net_buf_simple *buf) {
  RailClient::onScanResult(info, buf);
}

struct bt_le_scan_cb rail_scan_cb = {
    .recv = scanRecv,
};

void connectedCallback(struct bt_conn *conn, uint8_t err) {
  if (isCentral(conn)) {
    RailClient::onConnected(conn, err);
  }
}

void disconnectedCallback(struct bt_conn *conn, uint8_t reason) {
  if (isCentral(conn)) {
    RailClient::onDisconnected(conn, reason);
  }
}

void securityChangedCallback(struct bt_conn *conn, bt_security_t level,
                             enum bt_security_err err) {
  if (isCentral(conn)) {
    RailClient::onSecurityChanged(conn, level, err);
  }
}

BT_CONN_CB_DEFINE(rail_conn_callbacks) = {
    .connected = connectedCallback,
    .disconnected = disconnectedCallback,
    .security_changed = securityChangedCallback,
};

// The rail accepts every pairing request (just works), so do we.
void authCancel(struct bt_conn *conn) { LOG_WRN("pairing cancelled"); }

void authPairingConfirm(struct bt_conn *conn) {
  bt_conn_auth_pairing_confirm(conn);
}

const struct bt_conn_auth_cb rail_auth_callbacks = {
    .passkey_display = nullptr,
    .passkey_entry = nullptr,
    .passkey_confirm = nullptr,
    .cancel = authCancel,
    .pairing_confirm = authPairingConfirm,
};

} // namespace

// --- state / listeners -------------------------------------------------------

void RailClient::setState(State next) {
  if (state_ == next) {
    return;
  }
  state_ = next;
  LOG_INF("state -> %d", static_cast<int>(next));
  if (state_listener_ != nullptr) {
    state_listener_(next, state_listener_user_);
  }
}

void RailClient::setStateListener(StateListener listener, void *user) {
  state_listener_ = listener;
  state_listener_user_ = user;
}

void RailClient::setStatusListener(StatusListener listener, void *user) {
  status_listener_ = listener;
  status_listener_user_ = user;
}

// --- lifecycle ---------------------------------------------------------------

int RailClient::init() {
  int err = bt_conn_auth_cb_register(&rail_auth_callbacks);
  if (err != 0) {
    LOG_ERR("auth cb register: %d", err);
    return err;
  }
  err = bt_enable(nullptr);
  if (err != 0) {
    LOG_ERR("bt_enable: %d", err);
    return err;
  }
  bt_le_scan_cb_register(&rail_scan_cb);
  k_work_init(&setup_work_, setupWorkHandler);
  k_timer_init(&scanTimeout_, scanTimeoutExpired, nullptr);
  if (IS_ENABLED(CONFIG_BT_SETTINGS)) {
    settings_load();
  }
  setState(State::Idle);
  return 0;
}

// Searching for a rail ends by itself after the configured time.
void RailClient::scanTimeoutExpired(struct k_timer *timer) {
  ARG_UNUSED(timer);
  if (state_ != State::Scanning) {
    return;
  }
  LOG_INF("no rail found in %d s", CONFIG_REMOTE_SCAN_TIMEOUT_S);
  int err = bt_le_scan_stop();
  if (err != 0) {
    LOG_WRN("scan stop: %d", err);
  }
  setState(State::Idle);
}

int RailClient::startScan() {
  if (state_ == State::Off) {
    return -ENODEV;
  }
  if (conn_ != nullptr) {
    return -EALREADY;
  }
  if (state_ == State::Scanning) {
    return 0;
  }

  struct bt_le_scan_param param = {
      .type = BT_LE_SCAN_TYPE_ACTIVE,
      .options = BT_LE_SCAN_OPT_NONE,
      .interval = BT_GAP_SCAN_FAST_INTERVAL,
      .window = BT_GAP_SCAN_FAST_WINDOW,
      .timeout = 0,
      .interval_coded = 0,
      .window_coded = 0,
  };
  int err = bt_le_scan_start(&param, nullptr);
  if (err != 0) {
    LOG_WRN("scan start: %d", err);
    return err;
  }
  forgetSeen();
  setState(State::Scanning);
  k_timer_start(&scanTimeout_, K_SECONDS(CONFIG_REMOTE_SCAN_TIMEOUT_S),
                K_NO_WAIT);
  scanDeadlineMs_ = k_uptime_get() + 1000 * CONFIG_REMOTE_SCAN_TIMEOUT_S;
  return 0;
}

int RailClient::secondsRemaining() {
  if (state_ != State::Scanning) {
    return 0;
  }
  int64_t left = scanDeadlineMs_ - k_uptime_get();
  return left > 0 ? static_cast<int>((left + 999) / 1000) : 1;
}

uint16_t RailClient::packetSize() {
  if (conn_ == nullptr) {
    return 0;
  }
  return bt_gatt_get_mtu(conn_);
}

int RailClient::stopScan() {
  k_timer_stop(&scanTimeout_);
  if (state_ != State::Scanning) {
    return 0;
  }
  int err = bt_le_scan_stop();
  if (err == 0) {
    setState(State::Idle);
  }
  return err;
}

int RailClient::disconnect() {
  if (conn_ == nullptr) {
    return 0;
  }
  return bt_conn_disconnect(conn_, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
}

// --- scanning / connection ---------------------------------------------------

void RailClient::onScanResult(const struct bt_le_scan_recv_info *info,
                              struct net_buf_simple *buf) {
  if (state_ != State::Scanning || conn_ != nullptr) {
    return;
  }

  const char *name = nullptr;
  size_t prefixLen = 0;
  bool isRail = advertisementNamesRail(buf, &name, &prefixLen);
  bool isScanResponse = (info->adv_type == BT_GAP_ADV_TYPE_SCAN_RSP);
  bool isConnectable = (info->adv_type == BT_GAP_ADV_TYPE_ADV_IND);

  // The terminal shows each device once per 10 s, so a rail that does not
  // advertise can be told from a remote that does not match it.
  if (!logOnce(info->addr, isConnectable, name != nullptr)) {
    if (name != nullptr) {
      LOG_INF("seen %s rssi %d: %.*s", addrStr(info->addr), info->rssi, 31,
              name);
    } else if (isConnectable) {
      LOG_INF("seen %s rssi %d: (unnamed)", addrStr(info->addr), info->rssi);
    }
  }

  if (!isRail) {
    return;
  }
  // The rail's name arrives in its scan response; connect once the same
  // address has also been seen advertising as connectable.
  if (!isConnectable && !wasConnectable(info->addr)) {
    return;
  }

  LOG_INF("rail found (rssi %d), connecting", info->rssi);
  k_timer_stop(&scanTimeout_);
  int err = bt_le_scan_stop();
  if (err != 0) {
    LOG_WRN("scan stop: %d", err);
  }
  setState(State::Connecting);

  // Scan continuously for up to 5 s (interval and window in 0.625 ms units).
  struct bt_conn_le_create_param create =
      BT_CONN_LE_CREATE_PARAM_INIT(BT_CONN_LE_OPT_NONE, 0x0060, 0x0060);
  create.timeout = 0x1388; // 5 s
  struct bt_le_conn_param conn_param =
      BT_LE_CONN_PARAM_INIT(BT_GAP_INIT_CONN_INT_MIN, BT_GAP_INIT_CONN_INT_MAX,
                            0, BT_GAP_MS_TO_CONN_TIMEOUT(4000));
  err = bt_conn_le_create(info->addr, &create, &conn_param, &conn_);
  if (err != 0) {
    LOG_WRN("connect: %d", err);
    conn_ = nullptr;
    setState(State::Idle);
  }
}

void RailClient::onConnected(struct bt_conn *conn, uint8_t err) {
  if (err != 0) {
    LOG_WRN("connect failed: %u", err);
    if (conn_ != nullptr) {
      bt_conn_unref(conn_);
      conn_ = nullptr;
    }
    setState(State::Idle);
    return;
  }
  LOG_INF("connected, requesting encryption");
  // The rail's characteristics require an encrypted link, which triggers
  // pairing on the first connect and is a no-op afterwards (bond in settings).
  int sec = bt_conn_set_security(conn_, BT_SECURITY_L2);
  if (sec != 0) {
    LOG_WRN("set security: %d", sec);
    disconnect();
  }
}

void RailClient::onSecurityChanged(struct bt_conn *conn, bt_security_t level,
                                   enum bt_security_err err) {
  if (err != 0) {
    LOG_ERR("pairing failed: %d", err);
    disconnect();
    return;
  }
  if (level < BT_SECURITY_L2) {
    LOG_INF("security level %u, waiting for encryption", level);
    return;
  }
  LOG_INF("link encrypted, discovering service");
  if (int d = startDiscovery(); d != 0) {
    LOG_ERR("discover: %d", d);
    disconnect();
  }
}

void RailClient::onDisconnected(struct bt_conn *conn, uint8_t reason) {
  LOG_INF("disconnected, reason 0x%02x", reason);
  // A setup that was scheduled but not yet run belongs to this connection.
  k_work_cancel(&setup_work_);
  if (conn_ != nullptr) {
    bt_conn_unref(conn_);
    conn_ = nullptr;
  }
  cmd_handle_ = 0;
  status_handle_ = 0;
  subscribe_params_.notify = nullptr;
  subscribe_params_.ccc_handle = 0;
  setState(State::Idle);
}

// --- GATT discovery / subscription ------------------------------------------

int RailClient::startDiscovery() {
  discover_params_.uuid = &rail_service_uuid.uuid;
  discover_params_.func = onDiscover;
  discover_params_.start_handle = 0x0001;
  discover_params_.end_handle = kHandleMax;
  discover_params_.type = BT_GATT_DISCOVER_PRIMARY;
  return bt_gatt_discover(conn_, &discover_params_);
}

uint8_t RailClient::onDiscover(struct bt_conn *conn,
                               const struct bt_gatt_attr *attr,
                               struct bt_gatt_discover_params *params) {
  if (attr == nullptr) {
    if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC && cmd_handle_ != 0 &&
        status_handle_ != 0) {
      // The stack still owns discover_params_ until this callback returns.
      // bt_gatt_subscribe memsets ccc_discover_params_ and reuses the ATT
      // channel; running it here would start a second discovery while
      // discover_params_ is still in use by the stack, so the setup runs
      // from the system work queue instead.
      k_work_submit(&setup_work_);
      return BT_GATT_ITER_STOP;
    }
    LOG_WRN("PWA service or characteristics not found");
    disconnect();
    return BT_GATT_ITER_STOP;
  }

  if (params->type == BT_GATT_DISCOVER_PRIMARY) {
    auto *svc = static_cast<struct bt_gatt_service_val *>(attr->user_data);
    if (bt_uuid_cmp(svc->uuid, &rail_service_uuid.uuid) != 0) {
      return BT_GATT_ITER_CONTINUE;
    }
    LOG_INF("PWA service found, handles %u-%u", attr->handle, svc->end_handle);
    params->uuid = nullptr;
    params->type = BT_GATT_DISCOVER_CHARACTERISTIC;
    params->start_handle = attr->handle;
    params->end_handle = svc->end_handle;
    if (int err = bt_gatt_discover(conn, params); err != 0) {
      LOG_ERR("characteristic discovery: %d", err);
      disconnect();
    }
    return BT_GATT_ITER_STOP;
  }

  if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
    auto *chrc = static_cast<struct bt_gatt_chrc *>(attr->user_data);
    if (bt_uuid_cmp(chrc->uuid, &rail_cmd_uuid.uuid) == 0) {
      cmd_handle_ = attr->handle + 1; // value attribute follows the declaration
      LOG_INF("command value handle %u", cmd_handle_);
    } else if (bt_uuid_cmp(chrc->uuid, &rail_status_uuid.uuid) == 0) {
      status_handle_ = attr->handle + 1;
      LOG_INF("status value handle %u", status_handle_);
    }
    return BT_GATT_ITER_CONTINUE;
  }

  return BT_GATT_ITER_CONTINUE;
}

void RailClient::setupWorkHandler(struct k_work *work) {
  ARG_UNUSED(work);
  // The rail may have disconnected between the discovery callback and now.
  if (conn_ == nullptr || state_ != State::Connecting) {
    return;
  }
  if (finishSetup(conn_) != 0) {
    disconnect();
  }
}

int RailClient::finishSetup(struct bt_conn *conn) {
  // The parameters carry the completion callback and must outlive the
  // request, so they are static.
  static struct bt_gatt_exchange_params mtuParams = {
      .func =
          [](struct bt_conn *c, uint8_t err,
             struct bt_gatt_exchange_params *params) {
            ARG_UNUSED(params);
            if (err != 0) {
              LOG_WRN("mtu exchange failed: %u", err);
            }
            LOG_INF("mtu is %u", bt_gatt_get_mtu(c));
          },
  };
  int err = bt_gatt_exchange_mtu(conn, &mtuParams);
  if (err != 0) {
    LOG_WRN("mtu exchange: %d", err);
  }
  subscribe_params_.notify = onNotify;
  subscribe_params_.value = BT_GATT_CCC_NOTIFY;
  subscribe_params_.value_handle = status_handle_;
  subscribe_params_.min_security = BT_SECURITY_L2;
  subscribe_params_.end_handle = kHandleMax;
  // 0 is BT_GATT_AUTO_DISCOVER_CCC_HANDLE: find the CCC again on every
  // connection, because its handle may differ between rails.
  subscribe_params_.ccc_handle = 0;
  // bt_gatt_subscribe uses disc_params for its own descriptor discovery,
  // which rewrites the struct it points at, so keep it separate from
  // discover_params_, which the service discovery of the next connection
  // reuses.
  subscribe_params_.disc_params = &ccc_discover_params_;
  err = bt_gatt_subscribe(conn, &subscribe_params_);
  if (err == -EALREADY) {
    // The stack still lists subscribe_params_ for this peer (its entry
    // outlived an earlier connection), so notifications are already set up.
    LOG_WRN("already subscribed, ready");
  } else if (err != 0) {
    LOG_ERR("subscribe: %s (%d)", strerror(-err), err);
    return err;
  } else {
    LOG_INF("subscribed to status, ready");
  }
  setState(State::Ready);
  return 0;
}

uint8_t RailClient::onNotify(struct bt_conn *conn,
                             struct bt_gatt_subscribe_params *params,
                             const void *data, uint16_t length) {
  LOG_INF("status %u bytes: %.*s", length, length > 60 ? 60 : length,
          static_cast<const char *>(data));
  if (status_listener_ != nullptr) {
    status_listener_(static_cast<const char *>(data), length,
                     status_listener_user_);
  }
  return BT_GATT_ITER_CONTINUE;
}

// --- commands ----------------------------------------------------------------

int RailClient::sendCommand(const char *fmt, ...) {
  if (state_ != State::Ready || conn_ == nullptr || cmd_handle_ == 0) {
    return -ENOTCONN;
  }
  char cmd[kCmdMaxLen];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(cmd, sizeof(cmd), fmt, args);
  va_end(args);
  if (n < 0 || n >= static_cast<int>(sizeof(cmd))) {
    return -EMSGSIZE;
  }
  return bt_gatt_write_without_response(conn_, cmd_handle_, cmd, n, false);
}
