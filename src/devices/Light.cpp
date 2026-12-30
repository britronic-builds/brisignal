// SPDX-License-Identifier: GPL-3.0-only
#include "Light.h"

namespace lwp3 {

bool Light::setBrightness(int percent, CommandCallback callback) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  const uint8_t data[] = {static_cast<uint8_t>(percent)};
  if (!writeLatest(kStartPowerMode, data, sizeof(data), std::move(callback))) return false;
  brightness_ = data[0];
  return true;
}

}  // namespace lwp3
