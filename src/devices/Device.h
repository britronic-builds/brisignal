// SPDX-License-Identifier: GPL-3.0-only
//
// Base of the typed device classes. They are obtained with Port::as<T>().
#pragma once

#include "../hub/Port.h"

namespace lwp3 {

// A device class is a thin layer on top of a Port. It lives in the port, so it is valid as long
// as the port, i.e. until Hub::onDeviceDetached or HubManager::onDisconnected for it returns.
//
// Applications can add classes for further devices. They need a constructor with a Port& and
// `static bool supports(IoType type)`, and have to fit into Port::kDeviceStorageSize.
class Device {
 public:
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;

  Port& port() const { return port_; }

 protected:
  explicit Device(Port& port) : port_(port) {}
  virtual ~Device() = default;

  // Called for every value of the port, before Port::onValue.
  virtual void handleValue(const ByteView& value) { (void)value; }

  // Selects a mode, unless this was the last request already.
  bool selectMode(uint8_t mode, uint32_t deltaInterval, bool notify) {
    return port_.requestInputFormat(mode, deltaInterval, notify);
  }
  // Whether values currently belong to this mode.
  bool isModeActive(uint8_t mode) const {
    PortInputFormatMessage format;
    return port_.inputFormat(format) && format.mode == mode;
  }
  // Writes a value to a mode. If the previous one for the same mode is still waiting and has no
  // callback, it is replaced, so that fast changes do not pile up.
  bool writeLatest(uint8_t mode, const uint8_t* data, size_t size, CommandCallback callback) {
    return port_.writeLatestModeData(mode, data, size, false, std::move(callback));
  }
  // Like selectMode() followed by writeLatest(), for devices that ignore values for another mode.
  // If the mode cannot be selected, the value is not sent and `callback` gets that result.
  bool writeInMode(uint8_t mode, const uint8_t* data, size_t size, CommandCallback callback) {
    return selectMode(mode, 1, false) &&
           port_.writeLatestModeData(mode, data, size, true, std::move(callback));
  }

 private:
  friend class Hub;
  friend class Port;

  Port& port_;
};

}  // namespace lwp3
