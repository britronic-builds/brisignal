// SPDX-License-Identifier: GPL-3.0-only
#include "Scanner.h"

namespace lwp3 {

namespace {
// Pause before the transport is asked again after it refused to start a scan.
constexpr uint32_t kRetryIntervalMs = 100;
}  // namespace

void Scanner::start(uint32_t durationMs, uint32_t now) {
  seenCount_ = 0;
  endless_ = durationMs == 0;
  remaining_ = durationMs;
  endPending_ = false;
  attemptFailed_ = false;
  // A running scan is restarted, so that the new duration applies.
  if (state_ == State::Running) pause(now);
  remaining_ = durationMs;
  wanted_ = true;
}

void Scanner::stop() {
  if (!wanted_) return;
  wanted_ = false;
  if (state_ == State::Running) {
    // The end is reported once the transport confirms it with onScanEnded().
    state_ = State::Stopping;
    transport_.stopScan();
  } else if (state_ == State::Idle) {
    // Paused or not started yet: there is nothing to stop, only the end to report.
    endPending_ = true;
  }
}

void Scanner::pause(uint32_t now) {
  // If the transport is no longer scanning, the end by duration is about to be reported.
  if (state_ != State::Running || !transport_.isScanning()) return;
  if (!endless_) {
    const uint32_t elapsed = now - startedAt_;
    remaining_ = elapsed < remaining_ ? remaining_ - elapsed : 0;
  }
  state_ = State::Stopping;
  transport_.stopScan();
}

bool Scanner::update(uint32_t now, bool allowed) {
  // Start, or continue after a pause, as soon as no connection is being established.
  if (wanted_ && state_ == State::Idle) {
    if (!endless_ && remaining_ == 0) {
      // The pause used up the rest of the duration.
      wanted_ = false;
      endPending_ = true;
    } else if (allowed && (!attemptFailed_ || now - lastAttempt_ >= kRetryIntervalMs)) {
      lastAttempt_ = now;
      attemptFailed_ = !transport_.startScan(remaining_);
      if (!attemptFailed_) {
        state_ = State::Running;
        startedAt_ = now;
      }
    }
  }
  const bool ended = endPending_;
  endPending_ = false;
  return ended;
}

bool Scanner::onScanResult(const ScanResult& result, Advertisement& out) {
  if (!wanted_) return false;
  ManufacturerData data;
  if (!parseManufacturerData(result.manufacturerData, result.manufacturerDataSize, data)) {
    return false;
  }

  // Report a device once per scan, and again whenever its button is pressed or released.
  Seen* seen = nullptr;
  for (size_t i = 0; i < seenCount_ && seen == nullptr; ++i) {
    if (seen_[i].address == result.address) seen = &seen_[i];
  }
  if (seen != nullptr) {
    if (seen->buttonPressed == data.buttonPressed) return false;
    seen->buttonPressed = data.buttonPressed;
  } else if (seenCount_ < kMaxSeen) {
    seen_[seenCount_].address = result.address;
    seen_[seenCount_].buttonPressed = data.buttonPressed;
    ++seenCount_;
  }

  out = Advertisement();
  out.address = result.address;
  out.kind = data.kind;
  out.rssi = result.rssi;
  out.buttonPressed = data.buttonPressed;
  out.data = data;
  if (result.name != nullptr) {
    size_t length = 0;
    while (length < kMaxAdvertisedNameLength && result.name[length] != '\0') ++length;
    memcpy(out.name, result.name, length);
  }
  return true;
}

// The transport stopped scanning: by itself after the duration, or because of stop() or pause().
void Scanner::onScanEnded() {
  if (state_ == State::Running) wanted_ = false;  // the duration is over
  state_ = State::Idle;
  if (!wanted_) endPending_ = true;
}

}  // namespace lwp3
