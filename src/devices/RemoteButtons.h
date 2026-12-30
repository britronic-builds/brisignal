// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "Device.h"

namespace lwp3 {

// Values of the buttons, from Legoino (ButtonState), (c) 2020 Cornelius Munz, MIT License.
enum class RemoteButton : uint8_t {
  Released = 0x00,
  Plus = 0x01,
  Stop = 0x7F,  // the red button
  Minus = 0xFF,
};

enum class RemoteSide : uint8_t { Left, Right };

// English names, for debug output.
const char* remoteButtonName(RemoteButton button);
const char* remoteSideName(RemoteSide side);

// The three buttons on one side of the remote control 88010, which has two of these devices.
// The green button belongs to the remote control itself, see Hub::onButton().
class RemoteButtons final : public Device {
 public:
  using ButtonCallback = std::function<void(RemoteButtons& buttons, RemoteButton button)>;

  explicit RemoteButtons(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::RemoteButtons; }

  // Sets the callback, which is called when a button is pressed and with Released afterwards,
  // and tells the remote control to send values. Returns false if that command could not be
  // queued.
  //
  // According to Legoino, the remote control only sends values if this is done for both sides.
  bool onButton(ButtonCallback callback);

  // The button that is pressed at the moment. The device reports only one at a time.
  RemoteButton button() const { return button_; }

  // Left is the side with the lower port number (Legoino), seen with the plus buttons at the top.
  // Known as soon as both sides are attached, which is the case in HubManager::onConnected.
  RemoteSide side() const;

 private:
  void handleValue(const ByteView& value) override;

  ButtonCallback onButton_;
  RemoteButton button_ = RemoteButton::Released;
};

}  // namespace lwp3
