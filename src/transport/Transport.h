// SPDX-License-Identifier: GPL-3.0-only
//
// Interface between the protocol logic and a BLE stack.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace lwp3 {

struct BleAddress {
  uint8_t bytes[6] = {};  // most significant byte first, i.e. in display order
  uint8_t type = 0;       // 0 = public, 1 = random

  bool operator==(const BleAddress& other) const {
    return type == other.type && memcmp(bytes, other.bytes, sizeof(bytes)) == 0;
  }
  bool operator!=(const BleAddress& other) const { return !(*this == other); }
};

// A device found while scanning. The pointers are only valid during the callback.
struct ScanResult {
  BleAddress address;
  int8_t rssi = 0;
  const char* name = "";  // zero-terminated, empty if not advertised
  // Starts with the manufacturer ID, suitable for parseManufacturerData().
  const uint8_t* manufacturerData = nullptr;
  size_t manufacturerDataSize = 0;
};

// Identifies a connection from connect() until the Disconnected event.
using ConnectionId = uint8_t;
constexpr ConnectionId kInvalidConnection = 0xFF;

enum class ConnectionState : uint8_t {
  Disconnected,
  Connecting,
  // The LWP characteristic was found and notifications are enabled: write() may be used.
  Connected,
};

// Receives the events of a Transport. All methods are called from Transport::update() only,
// never from a BLE task and never from within another Transport method.
class TransportListener {
 public:
  virtual void onScanResult(const ScanResult& result) = 0;
  // The scan ended, either after its duration or by stopScan().
  virtual void onScanEnded() = 0;
  // `state` is Connected or Disconnected. The latter also reports a failed attempt.
  virtual void onConnectionStateChanged(ConnectionId connection, ConnectionState state) = 0;
  // `data` is one notification, i.e. one LWP message. It is only valid during the callback.
  virtual void onNotification(ConnectionId connection, const uint8_t* data, size_t size) = 0;

 protected:
  ~TransportListener() = default;
};

// No method blocks. Results are reported to the listener from update().
class Transport {
 public:
  virtual ~Transport() = default;

  // Initialises the BLE stack.
  virtual bool begin() = 0;
  // Delivers pending events to the listener. Has to be called regularly.
  virtual void update() = 0;
  // `listener` has to outlive the transport; nullptr removes it.
  virtual void setListener(TransportListener* listener) = 0;

  // Scans for devices that advertise the LWP service. A duration of 0 scans until stopScan().
  // Returns false if the scan cannot be started, e.g. while a connection is established or
  // before the end of the previous scan was reported. A device may be reported repeatedly.
  virtual bool startScan(uint32_t durationMs) = 0;
  virtual void stopScan() = 0;
  virtual bool isScanning() const = 0;

  // Starts a connection attempt and ends a running scan, because BLE stacks cannot do both at
  // the same time. Returns kInvalidConnection if no attempt can be started.
  virtual ConnectionId connect(const BleAddress& address) = 0;
  virtual void disconnect(ConnectionId connection) = 0;
  virtual ConnectionState connectionState(ConnectionId connection) const = 0;

  // Writes one LWP message without response (chapter 3). The data is copied. Returns false if
  // the connection is not in the state Connected or if the BLE stack cannot accept the data.
  virtual bool write(ConnectionId connection, const uint8_t* data, size_t size) = 0;
};

}  // namespace lwp3
