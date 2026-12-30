// SPDX-License-Identifier: GPL-3.0-only
#include "RemoteButtons.h"

#include "../hub/Hub.h"

namespace lwp3 {

namespace {
// Called "RCKEY" by the device: one value of 8 bits.
constexpr uint8_t kButtonMode = 0x00;
}  // namespace

const char* remoteButtonName(RemoteButton button) {
  switch (button) {
    case RemoteButton::Released:
      return "released";
    case RemoteButton::Plus:
      return "plus";
    case RemoteButton::Stop:
      return "stop";
    case RemoteButton::Minus:
      return "minus";
  }
  return "unknown";
}

const char* remoteSideName(RemoteSide side) { return side == RemoteSide::Left ? "left" : "right"; }

bool RemoteButtons::onButton(ButtonCallback callback) {
  onButton_ = std::move(callback);
  return selectMode(kButtonMode, 1, true);
}

RemoteSide RemoteButtons::side() const {
  Hub& hub = port().hub();
  for (size_t i = 0; Port* other = hub.portAt(i); ++i) {
    if (other->ioType() == IoType::RemoteButtons && other->id() < port().id()) {
      return RemoteSide::Right;
    }
  }
  return RemoteSide::Left;
}

void RemoteButtons::handleValue(const ByteView& value) {
  uint8_t raw;
  if (!isModeActive(kButtonMode) || !value.getUInt8(0, raw)) return;
  const auto button = static_cast<RemoteButton>(raw);
  if (button != RemoteButton::Released && button != RemoteButton::Plus &&
      button != RemoteButton::Stop && button != RemoteButton::Minus) {
    return;
  }
  if (button == button_) return;
  button_ = button;
  if (onButton_) onButton_(*this, button);
}

}  // namespace lwp3
