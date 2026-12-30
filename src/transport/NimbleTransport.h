// SPDX-License-Identifier: GPL-3.0-only
//
// Transport for the ESP32, based on NimBLE-Arduino 2.x.
#pragma once

#ifdef ARDUINO

#include "Transport.h"

namespace lwp3 {

// The callbacks of the BLE stack only put data into a queue, which update() empties. Finding
// the characteristic and enabling notifications block in NimBLE-Arduino. They run in a task of
// their own, which handles one connection attempt after the other.
//
// There is only one instance, because there is only one BLE stack. The application may use
// NimBLE-Arduino for other purposes as well, except for NimBLEScan.
class NimbleTransport final : public Transport {
 public:
  static NimbleTransport& instance();

  // Blocks until the BLE stack is running.
  bool begin() override;
  void update() override;
  void setListener(TransportListener* listener) override { listener_ = listener; }

  bool startScan(uint32_t durationMs) override;
  void stopScan() override;
  bool isScanning() const override { return scanning_; }

  ConnectionId connect(const BleAddress& address) override;
  void disconnect(ConnectionId connection) override;
  ConnectionState connectionState(ConnectionId connection) const override;
  bool write(ConnectionId connection, const uint8_t* data, size_t size) override;

  // Connections the BLE stack is configured for, see "Number of connections" in README.md.
  static size_t maxConnections();
  // Notifications lost because update() was not called often enough or because they were longer
  // than any message of the protocol.
  uint32_t droppedNotifications() const;

 private:
  NimbleTransport() = default;

  TransportListener* listener_ = nullptr;
  bool started_ = false;
  bool scanning_ = false;
  bool scanEndPending_ = false;
};

}  // namespace lwp3

#endif  // ARDUINO
