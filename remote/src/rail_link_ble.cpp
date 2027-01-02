#include "rail_link.h"

#include <cerrno>
#include <cstdarg>
#include <cstdio>

#include "rail_client.h"

// Bluetooth link: forwards to the BLE central that speaks the rail's PWA
// GATT service. Built for the ESP32-S3-BOX-3.

namespace {

RailLinkState toLinkState(RailClient::State state) {
  switch (state) {
  case RailClient::State::Off:
    return RailLinkState::Off;
  case RailClient::State::Idle:
    return RailLinkState::Idle;
  case RailClient::State::Scanning:
    return RailLinkState::Scanning;
  case RailClient::State::Connecting:
    return RailLinkState::Connecting;
  case RailClient::State::Ready:
    return RailLinkState::Ready;
  }
  return RailLinkState::Off;
}

RailLink::StateListener stateListener = nullptr;
void *stateListenerUser = nullptr;
RailLink::StatusListener statusListener = nullptr;
void *statusListenerUser = nullptr;

void onRailState(RailClient::State state, void *user) {
  ARG_UNUSED(user);
  if (stateListener != nullptr) {
    stateListener(toLinkState(state), stateListenerUser);
  }
}

void onRailStatus(const char *data, size_t len, void *user) {
  ARG_UNUSED(user);
  if (statusListener != nullptr) {
    statusListener(data, len, statusListenerUser);
  }
}

} // namespace

namespace RailLink {

int init() { return RailClient::init(); }

RailLinkState state() { return toLinkState(RailClient::state()); }

int startScan() { return RailClient::startScan(); }

int secondsRemaining() { return RailClient::secondsRemaining(); }

uint16_t packetSize() { return RailClient::packetSize(); }

int stopScan() { return RailClient::stopScan(); }

int disconnect() { return RailClient::disconnect(); }

int sendCommand(const char *fmt, ...) {
  char cmd[128];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(cmd, sizeof(cmd), fmt, args);
  va_end(args);
  if (n < 0 || n >= static_cast<int>(sizeof(cmd))) {
    return -EMSGSIZE;
  }
  return RailClient::sendCommand("%s", cmd);
}

void setStateListener(StateListener listener, void *user) {
  stateListener = listener;
  stateListenerUser = user;
  RailClient::setStateListener(onRailState, nullptr);
}

void setStatusListener(StatusListener listener, void *user) {
  statusListener = listener;
  statusListenerUser = user;
  RailClient::setStatusListener(onRailStatus, nullptr);
}

} // namespace RailLink
