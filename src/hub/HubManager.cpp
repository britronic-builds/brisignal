// SPDX-License-Identifier: GPL-3.0-only
#include "HubManager.h"

#ifdef ARDUINO
#include <Arduino.h>

#include "../transport/NimbleTransport.h"
#endif

namespace lwp3 {

#ifdef ARDUINO
HubManager::HubManager()
    : HubManager(NimbleTransport::instance(), [] { return static_cast<uint32_t>(millis()); }) {}
#endif

HubManager::HubManager(Transport& transport, Clock clock)
    : transport_(transport), clock_(clock), scanner_(transport) {}

HubManager::~HubManager() { transport_.setListener(nullptr); }

bool HubManager::begin() {
  transport_.setListener(this);
  return transport_.begin();
}

void HubManager::update() {
  if (updating_) return;  // called from a callback
  updating_ = true;

  transport_.update();

  const uint32_t now = clock_();
  for (size_t i = 0; i < kMaxHubs; ++i) {
    Hub& hub = hubs_[i];
    // A hub that has just finished its initialisation is reported once.
    if (hub.isReady() && !reported_[i]) {
      reported_[i] = true;
      automatic_[i] = false;
      removeLost(hub.address());
      if (onConnected_) onConnected_(hub);
    }
    hub.announcePorts();
    hub.update(now, [this](Hub& sender, const uint8_t* data, size_t size) {
      if (onRawMessage_) onRawMessage_(sender, MessageDirection::Sent, data, size);
    });
  }

  updateReconnect(now);
  if (scanner_.update(now, !isConnecting())) {
    // A scan has ended. The search for lost hubs is not reported; it starts its next pause, which
    // gets longer with every unsuccessful scan.
    if (backgroundScan_) {
      backgroundScan_ = false;
      pauseStart_ = now;
      pause_ = reconnectPause(pauseStep_);
      if (pauseStep_ < 0xFF) ++pauseStep_;
    } else if (onScanEnded_) {
      onScanEnded_();
    }
  }
  updating_ = false;
}

void HubManager::startScan(uint32_t durationMs) {
  backgroundScan_ = false;  // lost hubs are found by this scan as well
  scanner_.start(durationMs, clock_());
}

void HubManager::stopScan() {
  if (!backgroundScan_) scanner_.stop();
}

Hub* HubManager::connect(const BleAddress& address) {
  // If a connection to this address exists or is being established, it is returned.
  for (size_t i = 0; i < kMaxHubs; ++i) {
    Hub& hub = hubs_[i];
    if (hub.state() == HubState::Disconnected || hub.address() != address) continue;
    if (hub.state() == HubState::Closing) return nullptr;
    automatic_[i] = false;  // the application wants to know the result now
    return &hub;
  }
  return openHub(address);
}

// There must not be a connection to this address.
Hub* HubManager::openHub(const BleAddress& address) {
  Hub* free = nullptr;
  for (Hub& hub : hubs_) {
    if (free == nullptr && hub.state() == HubState::Disconnected) free = &hub;
  }
  if (free == nullptr) return nullptr;
  scanner_.pause(clock_());
  const ConnectionId connection = transport_.connect(address);
  if (connection == kInvalidConnection) return nullptr;
  free->open(transport_, connection, address);
  return free;
}

Hub* HubManager::connect(const Advertisement& advertisement) {
  Hub* hub = connect(advertisement.address);
  if (hub != nullptr && hub->state() == HubState::Connecting) {
    hub->setAdvertisedData(advertisement.kind, advertisement.name);
  }
  return hub;
}

Hub* HubManager::hubAt(size_t index) {
  for (Hub& hub : hubs_) {
    if (hub.isReady() && index-- == 0) return &hub;
  }
  return nullptr;
}

size_t HubManager::hubCount() const {
  size_t count = 0;
  for (const Hub& hub : hubs_) count += hub.isReady() ? 1 : 0;
  return count;
}

Hub* HubManager::findHub(ConnectionId connection) {
  for (Hub& hub : hubs_) {
    if (hub.state() != HubState::Disconnected && hub.connection_ == connection) return &hub;
  }
  return nullptr;
}

bool HubManager::isConnecting() const {
  for (const Hub& hub : hubs_) {
    if (hub.state() == HubState::Connecting) return true;
  }
  return false;
}

void HubManager::onScanResult(const ScanResult& result) {
  Advertisement advertisement;
  // Before the scanner, which suppresses devices it has seen already.
  reconnect(result);
  if (backgroundScan_) return;
  if (scanner_.onScanResult(result, advertisement) && onDiscovered_) onDiscovered_(advertisement);
}

void HubManager::onConnectionStateChanged(ConnectionId connection, ConnectionState state) {
  Hub* hub = findHub(connection);
  if (hub == nullptr) return;
  if (state == ConnectionState::Connected) {
    if (hub->state() == HubState::Connecting) hub->onLinkUp();
    return;
  }
  if (state != ConnectionState::Disconnected) return;

  // The connection has ended. Decide whether the hub is to be searched again, then report the
  // end to the application and make the Hub object available for the next connection.
  const size_t index = static_cast<size_t>(hub - hubs_);
  const bool requested = hub->state() == HubState::Closing;  // by Hub::disconnect()
  hub->close();
  if (requested) {
    removeLost(hub->address());
  } else if (reported_[index]) {
    if (autoReconnect_) addLost(hub->address());
  } else if (LostHub* lost = findLost(hub->address())) {
    noteFailure(*lost);  // an attempt to reconnect failed
  }

  if (reported_[index]) {
    if (onDisconnected_) onDisconnected_(*hub);
  } else if (!automatic_[index] && onConnectFailed_) {
    onConnectFailed_(*hub);
  }
  reported_[index] = false;
  automatic_[index] = false;
  hub->reset();
}

// --- Lost hubs ----------------------------------------------------------------------------

constexpr uint32_t HubManager::kReconnectPausesMs[];

uint32_t HubManager::reconnectPause(uint8_t step) {
  constexpr size_t kCount = sizeof(kReconnectPausesMs) / sizeof(kReconnectPausesMs[0]);
  return kReconnectPausesMs[step < kCount ? step : kCount - 1];
}

HubManager::LostHub* HubManager::findLost(const BleAddress& address) {
  for (size_t i = 0; i < lostCount_; ++i) {
    if (lost_[i].address == address) return &lost_[i];
  }
  return nullptr;
}

void HubManager::noteFailure(LostHub& lost) {
  if (lost.failures < 0xFF) ++lost.failures;
  lost.failedAt = clock_();
}

void HubManager::addLost(const BleAddress& address) {
  removeLost(address);
  if (lostCount_ == kMaxHubs) removeLost(lost_[0].address);  // the oldest one
  lost_[lostCount_] = LostHub();
  lost_[lostCount_++].address = address;
  // Search at once, and more often again.
  pauseStep_ = 0;
  pause_ = 0;
}

void HubManager::removeLost(const BleAddress& address) {
  size_t kept = 0;
  for (size_t i = 0; i < lostCount_; ++i) {
    if (lost_[i].address != address) lost_[kept++] = lost_[i];
  }
  lostCount_ = kept;
}

bool HubManager::isReconnecting(const BleAddress& address) const {
  for (size_t i = 0; i < lostCount_; ++i) {
    if (lost_[i].address == address) return true;
  }
  return false;
}

void HubManager::cancelAutomaticAttempt(const BleAddress& address) {
  for (size_t i = 0; i < kMaxHubs; ++i) {
    if (automatic_[i] && hubs_[i].address() == address) hubs_[i].disconnect();
  }
}

void HubManager::forget(const BleAddress& address) {
  removeLost(address);
  cancelAutomaticAttempt(address);
}

void HubManager::setAutoReconnect(bool enable) {
  autoReconnect_ = enable;
  while (!enable && lostCount_ > 0) forget(BleAddress(lost_[0].address));
}

// Whether a scan is useful: a lost hub is not being connected and there is room for it.
bool HubManager::isLostHubMissing() const {
  size_t connecting = 0;
  bool room = false;
  for (const Hub& hub : hubs_) {
    if (hub.state() == HubState::Disconnected) {
      room = true;
    } else if (isReconnecting(hub.address())) {
      ++connecting;
    }
  }
  return room && lostCount_ > connecting;
}

// Starts and stops the scan that searches for lost hubs.
void HubManager::updateReconnect(uint32_t now) {
  if (backgroundScan_) {
    if (!isLostHubMissing()) scanner_.stop();
    return;
  }
  if (!isLostHubMissing() || scanner_.isActive() || isConnecting()) return;
  if (now - pauseStart_ < pause_) return;
  backgroundScan_ = true;
  scanner_.start(kReconnectScanMs, now);
}

// Connects to an advertising device if it is a lost hub.
void HubManager::reconnect(const ScanResult& result) {
  LostHub* lost = findLost(result.address);
  if (lost == nullptr) return;
  if (lost->failures > 0 &&
      clock_() - lost->failedAt < reconnectPause(static_cast<uint8_t>(lost->failures - 1))) {
    return;
  }
  for (const Hub& hub : hubs_) {
    if (hub.state() != HubState::Disconnected && hub.address() == result.address) return;
  }
  Hub* hub = openHub(result.address);
  if (hub == nullptr) {
    // The BLE stack has no free connection. Without a pause, every advertisement would interrupt
    // the scan.
    noteFailure(*lost);
    return;
  }
  automatic_[hub - hubs_] = true;
  ManufacturerData data;
  if (parseManufacturerData(result.manufacturerData, result.manufacturerDataSize, data)) {
    hub->setAdvertisedData(data.kind, result.name != nullptr ? result.name : "");
  }
}

void HubManager::onNotification(ConnectionId connection, const uint8_t* data, size_t size) {
  Hub* hub = findHub(connection);
  if (hub == nullptr) return;
  if (onRawMessage_) onRawMessage_(*hub, MessageDirection::Received, data, size);
  hub->onMessage(data, size);
}

}  // namespace lwp3
