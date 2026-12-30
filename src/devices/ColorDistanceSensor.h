// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// Colour and distance sensor 88007. Mode and value format are not part of the documentation;
// they are taken from Legoino, (c) 2020 Cornelius Munz, MIT License.
class ColorDistanceSensor final : public Device {
 public:
  using ColorCallback = std::function<void(ColorDistanceSensor& sensor, Color color)>;
  using DistanceCallback = std::function<void(ColorDistanceSensor& sensor, int millimeters)>;

  explicit ColorDistanceSensor(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::VisionSensor; }

  // Set the callback, which is called when the value changes, and tell the hub to send values.
  // Return false if that command could not be queued.
  bool onColor(ColorCallback callback);
  bool onDistance(DistanceCallback callback);

  // The last values. Color::None if there is no colour, -1 if the distance is not known yet.
  Color color() const { return color_; }
  int distance() const { return distance_; }  // millimeters

 private:
  void handleValue(const ByteView& value) override;
  bool subscribe();

  ColorCallback onColor_;
  DistanceCallback onDistance_;
  Color color_ = Color::None;
  int16_t distance_ = -1;
};

}  // namespace lwp3
