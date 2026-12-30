// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// A motor without rotation sensor: train motor 88011 and simple motors, e.g. of WeDo 2.0.
class BasicMotor final : public Device {
 public:
  explicit BasicMotor(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::TrainMotor || type == IoType::Motor; }

  // 3.32.1. -100..100 percent, negative = backwards. Larger values are limited. If the hub is
  // slower than the calls, only the latest value without a callback is sent.
  bool setPower(int percent, CommandCallback callback = nullptr);
  // Switches the power off, the motor coasts to a halt.
  bool stop(CommandCallback callback = nullptr);
  // Stops actively.
  bool brake(CommandCallback callback = nullptr);

  // The last power that was requested; 0 after stop() and brake().
  int power() const { return power_; }

 private:
  bool write(int8_t value, int power, CommandCallback callback);

  int8_t power_ = 0;
};

}  // namespace lwp3
