// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// LED light 88005. The documentation does not describe this device. Its type is taken from
// Legoino (see IoType) and it is assumed to be controlled like the power of a motor (3.32.1.).
class Light final : public Device {
 public:
  explicit Light(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::Light; }

  // 0..100 percent. Other values are limited.
  bool setBrightness(int percent, CommandCallback callback = nullptr);
  // The last brightness that was requested.
  int brightness() const { return brightness_; }

 private:
  uint8_t brightness_ = 0;
};

}  // namespace lwp3
