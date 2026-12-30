// SPDX-License-Identifier: GPL-3.0-only
#include "RgbLight.h"

namespace lwp3 {

bool RgbLight::write(uint8_t mode, const uint8_t* data, size_t size, CommandCallback callback) {
  // 6.1., note [M]: a colour is only shown if the light already is in the mode it belongs to.
  return writeInMode(mode, data, size, std::move(callback));
}

bool RgbLight::setColor(Color color, CommandCallback callback) {
  if (color > Color::White) return false;
  const uint8_t data[] = {static_cast<uint8_t>(color)};
  return write(kRgbLightColorMode, data, sizeof(data), std::move(callback));
}

bool RgbLight::setRgb(uint8_t red, uint8_t green, uint8_t blue, CommandCallback callback) {
  const uint8_t data[] = {red, green, blue};
  return write(kRgbLightRgbMode, data, sizeof(data), std::move(callback));
}

}  // namespace lwp3
