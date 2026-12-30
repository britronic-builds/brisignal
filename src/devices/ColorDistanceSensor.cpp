// SPDX-License-Identifier: GPL-3.0-only
#include "ColorDistanceSensor.h"

namespace lwp3 {

namespace {

// Legoino, getModeForDeviceType(): colour and distance in one value of four bytes.
constexpr uint8_t kColorDistanceMode = 0x08;

// Legoino, parseColor(): the sensor reports 1 for purple and 5 for green.
Color toColor(uint8_t raw) { return static_cast<Color>(raw == 1 || raw == 5 ? raw + 1 : raw); }

// Legoino, parseDistance(): whole inches and a fraction 1/n, with an offset of 20 mm.
int16_t toMillimeters(uint8_t inches, uint8_t fraction) {
  float distance = inches;
  if (fraction > 0) distance += 1.0f / static_cast<float>(fraction);
  const int result = static_cast<int>(distance * 25.4f) - 20;
  return static_cast<int16_t>(result > 0 ? result : 0);
}

}  // namespace

bool ColorDistanceSensor::subscribe() {
  // 3.22.: the subscription only reports changes, so the first value is requested.
  return selectMode(kColorDistanceMode, 1, true) && (distance_ >= 0 || port().requestValue());
}

bool ColorDistanceSensor::onColor(ColorCallback callback) {
  onColor_ = std::move(callback);
  return subscribe();
}

bool ColorDistanceSensor::onDistance(DistanceCallback callback) {
  onDistance_ = std::move(callback);
  return subscribe();
}

void ColorDistanceSensor::handleValue(const ByteView& value) {
  if (value.size < 4 || !isModeActive(kColorDistanceMode)) return;
  const Color color = toColor(value.data[0]);
  const int16_t distance = toMillimeters(value.data[1], value.data[3]);
  const bool colorChanged = color != color_;
  const bool distanceChanged = distance != distance_;
  color_ = color;
  distance_ = distance;
  if (colorChanged && onColor_) onColor_(*this, color);
  if (distanceChanged && onDistance_) onDistance_(*this, distance);
}

}  // namespace lwp3
