// SPDX-License-Identifier: GPL-3.0-only
//
// Search for LEGO devices: evaluates the advertising data and suppresses repeated reports.
#pragma once

#include "../protocol/Advertising.h"
#include "../transport/Transport.h"

namespace lwp3 {

// Longer names are cut off. Hubs use at most kMaxHubNameLength characters.
constexpr size_t kMaxAdvertisedNameLength = 31;

// A LEGO device found while scanning.
struct Advertisement {
  BleAddress address;
  HubKind kind{};
  char name[kMaxAdvertisedNameLength + 1] = {};
  int8_t rssi = 0;
  bool buttonPressed = false;
  ManufacturerData data;
};

// Used by HubManager. A scan can be paused, because a BLE stack cannot scan and establish a
// connection at the same time.
class Scanner {
 public:
  // Devices remembered to suppress repeated reports. Further ones are reported every time.
  static constexpr size_t kMaxSeen = 16;

  explicit Scanner(Transport& transport) : transport_(transport) {}

  // Starts with the next update(). A duration of 0 scans until stop().
  void start(uint32_t durationMs, uint32_t now);
  void stop();
  // Interrupts a running scan. It continues with the next update() that allows it. The
  // interruption does not count for the duration.
  void pause(uint32_t now);
  // True from start() until the end is reported, also while the scan is paused.
  bool isActive() const { return wanted_ || endPending_ || state_ == State::Stopping; }

  // Returns true once when the scan has ended. `allowed` is false as long as a connection is
  // being established.
  bool update(uint32_t now, bool allowed);

  // Returns true and sets `out` if the device is new or if its button state changed.
  bool onScanResult(const ScanResult& result, Advertisement& out);
  void onScanEnded();

 private:
  enum class State : uint8_t { Idle, Running, Stopping };

  struct Seen {
    BleAddress address;
    bool buttonPressed = false;
  };

  Transport& transport_;
  State state_ = State::Idle;
  bool wanted_ = false;      // a scan was requested and its duration is not over
  bool endPending_ = false;  // update() has to report the end
  bool endless_ = false;
  uint32_t remaining_ = 0;
  uint32_t startedAt_ = 0;
  uint32_t lastAttempt_ = 0;
  bool attemptFailed_ = false;
  Seen seen_[kMaxSeen];
  size_t seenCount_ = 0;
};

}  // namespace lwp3
