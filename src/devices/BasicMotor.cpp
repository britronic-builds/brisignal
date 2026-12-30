// SPDX-License-Identifier: GPL-3.0-only
#include "BasicMotor.h"

namespace lwp3 {

bool BasicMotor::write(int8_t value, int power, CommandCallback callback) {
  const uint8_t data[] = {static_cast<uint8_t>(value)};
  if (!writeLatest(kStartPowerMode, data, sizeof(data), std::move(callback))) return false;
  power_ = static_cast<int8_t>(power);
  return true;
}

bool BasicMotor::setPower(int percent, CommandCallback callback) {
  if (percent > 100) percent = 100;
  if (percent < -100) percent = -100;
  return write(static_cast<int8_t>(percent), percent, std::move(callback));
}

bool BasicMotor::stop(CommandCallback callback) {
  return write(kPowerFloat, 0, std::move(callback));
}

bool BasicMotor::brake(CommandCallback callback) {
  return write(kPowerBrake, 0, std::move(callback));
}

}  // namespace lwp3
