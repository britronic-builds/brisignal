// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// The battery voltage of a hub or remote control. See Hub::batteryLevel() for percent.
class VoltageSensor final : public Device {
 public:
  using VoltageCallback = std::function<void(VoltageSensor& sensor, int millivolts)>;

  explicit VoltageSensor(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::Voltage; }

  // Sets the callback, which is called when the voltage changes, and tells the hub to send
  // values. The scale differs between hubs, so the device is asked for it first. Returns false
  // if not all commands could be queued; calling it again is possible.
  bool onVoltage(VoltageCallback callback);

  // The last value, or -1 if it is not known yet.
  int millivolts() const { return millivolts_; }

 private:
  void handleValue(const ByteView& value) override;
  bool requestRange(ModeInformationType type, bool& requested);
  void handleRange(const CommandResult& result);
  void evaluate();

  VoltageCallback onVoltage_;
  ValueRange raw_;
  ValueRange si_;
  bool rawRequested_ = false;
  bool siRequested_ = false;
  bool hasValue_ = false;
  uint16_t value_ = 0;
  int millivolts_ = -1;
};

}  // namespace lwp3
