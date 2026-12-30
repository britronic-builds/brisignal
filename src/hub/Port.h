// SPDX-License-Identifier: GPL-3.0-only
//
// A device attached to a hub, addressed by the port ID the hub assigned to it.
#pragma once

#include <functional>
#include <new>
#include <type_traits>

#include "../protocol/Decoder.h"
#include "../protocol/Encoder.h"

namespace lwp3 {

class Device;
class Hub;
class Port;

enum class CommandStatus : uint8_t {
  Ok,
  Discarded,     // 3.38.: the hub discarded the output command
  Error,         // 3.8.: the hub answered with a generic error, see CommandResult::error
  Timeout,       // the hub did not answer
  Disconnected,  // the connection was closed before the hub answered
  Detached,      // the device was removed before the hub answered
};

// English name of the status, for debug output.
const char* commandStatusName(CommandStatus status);

struct CommandResult {
  CommandStatus status = CommandStatus::Ok;
  ErrorCode error{};  // only with CommandStatus::Error
  // The answer of the hub, or nullptr if there is none. Only valid during the callback.
  const MessageView* reply = nullptr;

  bool ok() const { return status == CommandStatus::Ok; }
};

using CommandCallback = std::function<void(const CommandResult& result)>;

// Commands are queued by the hub and sent one after the other. They return false if they were
// not queued because the queue is full, an argument is invalid, the device is detached or the hub
// is not ready; the callback is not called in that case. Otherwise it is called exactly once from
// update().
//
// A Port is valid until the callback Hub::onDeviceDetached or HubManager::onDisconnected for
// it returns.
class Port {
 public:
  // Most data bytes of writeDirectModeData(), limited by the message size.
  static constexpr size_t kMaxModeDataSize = kSmallMessageCapacity - 7;

  // Room for the object of a device class.
  static constexpr size_t kDeviceStorageSize =
      2 * sizeof(std::function<void()>) + 8 * sizeof(void*);

  using ValueCallback = std::function<void(Port& port, const ByteView& value)>;
  using FeedbackCallback = std::function<void(Port& port, const PortFeedback& feedback)>;

  Port() = default;
  ~Port();
  Port(const Port&) = delete;
  Port& operator=(const Port&) = delete;

  // The typed interface to the device, e.g. as<BasicMotor>(), or nullptr if T does not support
  // this device. Repeated calls return the same object, which is valid as long as the port. The
  // raw methods below remain usable.
  template <typename T>
  T* as();

  Hub& hub() const { return *hub_; }
  uint8_t id() const { return id_; }
  IoType ioType() const { return ioType_; }
  // Zero for a virtual port.
  const Version& hardwareRevision() const { return hardwareRevision_; }
  const Version& softwareRevision() const { return softwareRevision_; }
  // A virtual port combines the ports portIdA() and portIdB().
  bool isVirtual() const { return virtual_; }
  uint8_t portIdA() const { return portIdA_; }
  uint8_t portIdB() const { return portIdB_; }

  // 3.22. Selects the mode of the device. With `notify`, the hub sends the value whenever it
  // changed by at least `deltaInterval`.
  bool setInputFormat(uint8_t mode, uint32_t deltaInterval, bool notify,
                      CommandCallback callback = nullptr);
  // The input format the hub confirmed last (3.28.); false if there was none yet.
  bool inputFormat(PortInputFormatMessage& out) const;
  // 3.20. Requests the current value, which is passed to onValue() as well.
  bool requestValue(CommandCallback callback = nullptr);
  // Called for every value of the port. `value` is only valid during the callback; its format
  // depends on the active mode, see ModeInformationType::ValueFormat.
  void onValue(ValueCallback callback) { onValue_ = std::move(callback); }

  // 3.34. Writes to a mode of the device, e.g. the power of a motor. The callback reports
  // CommandStatus::Ok as soon as the hub accepted the command, even if it is still executed.
  bool writeDirectModeData(uint8_t mode, const uint8_t* data, size_t size,
                           CommandCallback callback = nullptr,
                           Startup startup = Startup::ExecuteImmediately);
  // 3.38. Called for every feedback about output commands of this port.
  void onFeedback(FeedbackCallback callback) { onFeedback_ = std::move(callback); }

  // 3.20. and 3.21. Queries the capabilities and modes. The answer is CommandResult::reply, to
  // be read with decodePortInformation() or decodePortModeInformation().
  bool requestInformation(PortInformationType type, CommandCallback callback);
  bool requestModeInformation(uint8_t mode, ModeInformationType type, CommandCallback callback);

 private:
  friend class Device;
  friend class Hub;

  // The address identifies a device class, because there is no RTTI.
  template <typename T>
  static const void* deviceTag() {
    static char tag;
    return &tag;
  }

  bool requestInputFormat(uint8_t mode, uint32_t deltaInterval, bool notify);
  bool writeLatestModeData(uint8_t mode, const uint8_t* data, size_t size, bool needsMode,
                           CommandCallback callback);
  // Back to the state of an unused port.
  void reset();

  bool enqueue(const uint8_t* message, size_t size, MessageType reply, uint8_t keySize,
               uint8_t key1, uint8_t key2, CommandCallback callback);

  Hub* hub_ = nullptr;
  uint8_t id_ = 0;
  bool attached_ = false;
  bool announced_ = false;  // Hub::onDeviceAttached was called
  bool virtual_ = false;
  uint8_t portIdA_ = 0;
  uint8_t portIdB_ = 0;
  IoType ioType_{};
  Version hardwareRevision_;
  Version softwareRevision_;
  bool hasInputFormat_ = false;
  PortInputFormatMessage inputFormat_;
  bool hasRequestedFormat_ = false;
  PortInputFormatMessage requestedFormat_;  // may still be waiting in the queue
  ValueCallback onValue_;
  FeedbackCallback onFeedback_;

  Device* device_ = nullptr;  // in deviceStorage_
  const void* deviceTag_ = nullptr;
  alignas(void*) uint8_t deviceStorage_[kDeviceStorageSize];
};

template <typename T>
T* Port::as() {
  static_assert(std::is_base_of<Device, T>::value, "T has to be a device class");
  static_assert(sizeof(T) <= kDeviceStorageSize && alignof(T) <= alignof(void*),
                "T does not fit into a port");
  if (!T::supports(ioType_)) return nullptr;
  if (device_ == nullptr) {
    device_ = new (deviceStorage_) T(*this);
    deviceTag_ = deviceTag<T>();
  }
  return deviceTag_ == deviceTag<T>() ? static_cast<T*>(device_) : nullptr;
}

}  // namespace lwp3
