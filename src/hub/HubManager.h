// SPDX-License-Identifier: GPL-3.0-only
//
// Finds hubs, connects to them and drives their state machines.
#pragma once

#include <functional>

#include "../transport/Transport.h"
#include "Hub.h"
#include "Scanner.h"

// Number of hubs that can be connected at the same time. The BLE stack has its own limit, see
// "Number of connections" in README.md.
#ifndef LWP3_MAX_HUBS
#define LWP3_MAX_HUBS 4
#endif

namespace lwp3 {

enum class MessageDirection : uint8_t { Received, Sent };

// All callbacks are called from update(), never from a BLE task. They may use every method of
// the library except HubManager::update(), but must not replace or remove themselves.
class HubManager final : private TransportListener {
 public:
  static constexpr size_t kMaxHubs = LWP3_MAX_HUBS;

  // Returns a time in milliseconds that may overflow, like millis().
  using Clock = uint32_t (*)();

  using DiscoveredCallback = std::function<void(const Advertisement& advertisement)>;
  using ScanEndedCallback = std::function<void()>;
  using HubCallback = std::function<void(Hub& hub)>;
  using RawMessageCallback =
      std::function<void(Hub& hub, MessageDirection direction, const uint8_t* data, size_t size)>;

#ifdef ARDUINO
  // Uses the Bluetooth radio of the ESP32.
  HubManager();
#endif
  // `transport` has to outlive the manager.
  HubManager(Transport& transport, Clock clock);
  ~HubManager();
  HubManager(const HubManager&) = delete;
  HubManager& operator=(const HubManager&) = delete;

  // Initialises the BLE stack. To be called from setup().
  bool begin();
  // Has to be called regularly from loop().
  void update();

  // Searches for devices, 0 = until stopScan(). connect() interrupts the search until the
  // connection is established.
  void startScan(uint32_t durationMs);
  void stopScan();
  // Only for startScan(), not for the search for lost hubs.
  bool isScanning() const { return scanner_.isActive() && !backgroundScan_; }

  // Called when a scan finds a device and again whenever its button is pressed or released.
  void onDiscovered(DiscoveredCallback callback) { onDiscovered_ = std::move(callback); }
  void onScanEnded(ScanEndedCallback callback) { onScanEnded_ = std::move(callback); }

  // Starts to connect. Every successful call is followed by onConnected or onConnectFailed.
  // Returns the existing object if there already is a connection to this address, and nullptr
  // if there are too many connections.
  Hub* connect(const BleAddress& address);
  Hub* connect(const Advertisement& advertisement);

  // The hub is ready: its name, kind, firmware version and battery level were read. Set the
  // callbacks of the hub here. They are removed when the connection is closed.
  void onConnected(HubCallback callback) { onConnected_ = std::move(callback); }
  // The hub was not found, does not support the protocol or the connection was closed before
  // onConnected.
  void onConnectFailed(HubCallback callback) { onConnectFailed_ = std::move(callback); }
  // Follows after every onConnected. The Hub and its ports must not be used after this call.
  void onDisconnected(HubCallback callback) { onDisconnected_ = std::move(callback); }

  // If the connection to a hub that was ready is lost, e.g. because it was switched off or out of
  // range, the library searches for its address and connects again. onConnected follows as for a
  // new connection, onConnectFailed does not. The hub is not searched after Hub::disconnect().
  //
  // The search alternates between short scans and pauses that become longer, see
  // kReconnectPausesMs. It is on by default. Switching it off forgets all lost hubs.
  void setAutoReconnect(bool enable);
  bool autoReconnect() const { return autoReconnect_; }
  // Whether this hub was lost and is searched. True in onDisconnected already.
  bool isReconnecting(const BleAddress& address) const;
  // Ends the search for a lost hub.
  void forget(const BleAddress& address);

  static constexpr uint32_t kReconnectScanMs = 5000;
  static constexpr uint32_t kReconnectPausesMs[] = {500, 1000, 2000, 5000, 10000, 15000};

  // `index` counts all hubs from 0 that are ready; nullptr if there are fewer.
  Hub* hubAt(size_t index);
  size_t hubCount() const;

  // For debug output: every message of every hub, before it is checked and evaluated. That
  // includes messages with an invalid length and those before onConnected.
  void onRawMessage(RawMessageCallback callback) { onRawMessage_ = std::move(callback); }

 private:
  void onScanResult(const ScanResult& result) override;
  void onScanEnded() override { scanner_.onScanEnded(); }
  void onConnectionStateChanged(ConnectionId connection, ConnectionState state) override;
  void onNotification(ConnectionId connection, const uint8_t* data, size_t size) override;

  // A hub whose connection was lost.
  struct LostHub {
    BleAddress address;
    uint8_t failures = 0;  // of the attempts to connect
    uint32_t failedAt = 0;
  };

  static uint32_t reconnectPause(uint8_t step);
  LostHub* findLost(const BleAddress& address);
  void noteFailure(LostHub& lost);
  void addLost(const BleAddress& address);
  void removeLost(const BleAddress& address);
  bool isLostHubMissing() const;
  void updateReconnect(uint32_t now);
  void reconnect(const ScanResult& result);
  void cancelAutomaticAttempt(const BleAddress& address);

  Hub* openHub(const BleAddress& address);
  Hub* findHub(ConnectionId connection);
  bool isConnecting() const;

  Transport& transport_;
  Clock clock_;
  Scanner scanner_;
  Hub hubs_[kMaxHubs];
  bool reported_[kMaxHubs] = {};   // onConnected was called
  bool automatic_[kMaxHubs] = {};  // the attempt was started by the search for lost hubs
  bool updating_ = false;

  bool autoReconnect_ = true;
  LostHub lost_[kMaxHubs];
  size_t lostCount_ = 0;
  bool backgroundScan_ = false;  // the scanner searches for lost hubs only
  uint8_t pauseStep_ = 0;
  uint32_t pauseStart_ = 0;
  uint32_t pause_ = 0;

  DiscoveredCallback onDiscovered_;
  ScanEndedCallback onScanEnded_;
  HubCallback onConnected_;
  HubCallback onConnectFailed_;
  HubCallback onDisconnected_;
  RawMessageCallback onRawMessage_;
};

}  // namespace lwp3
