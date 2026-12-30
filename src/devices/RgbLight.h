// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// The light in the button of a hub or remote control.
class RgbLight final : public Device {
 public:
  explicit RgbLight(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::RgbLight; }

  // 3.32.21. One of the colours 0..10, see Color. Returns false for others, e.g. Color::None.
  bool setColor(Color color, CommandCallback callback = nullptr);
  // 3.32.22.
  bool setRgb(uint8_t red, uint8_t green, uint8_t blue, CommandCallback callback = nullptr);
  bool off(CommandCallback callback = nullptr) {
    return setColor(Color::Black, std::move(callback));
  }

 private:
  bool write(uint8_t mode, const uint8_t* data, size_t size, CommandCallback callback);
};

}  // namespace lwp3
