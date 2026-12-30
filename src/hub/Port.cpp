// SPDX-License-Identifier: GPL-3.0-only
#include "Port.h"

#include "../devices/Device.h"
#include "Hub.h"

namespace lwp3 {

const char* commandStatusName(CommandStatus status) {
  switch (status) {
    case CommandStatus::Ok:
      return "ok";
    case CommandStatus::Discarded:
      return "discarded";
    case CommandStatus::Error:
      return "error";
    case CommandStatus::Timeout:
      return "timeout";
    case CommandStatus::Disconnected:
      return "disconnected";
    case CommandStatus::Detached:
      return "detached";
  }
  return "unknown";
}

Port::~Port() {
  if (device_ != nullptr) device_->~Device();
}

void Port::reset() {
  this->~Port();
  new (this) Port();
}

// The answer has the type `reply` and starts with the port ID, `key1` and `key2`, of which
// `keySize` bytes are compared.
bool Port::enqueue(const uint8_t* message, size_t size, MessageType reply, uint8_t keySize,
                   uint8_t key1, uint8_t key2, CommandCallback callback) {
  if (!attached_) return false;
  return hub_->enqueue(message, size, {reply, keySize, {id_, key1, key2}}, std::move(callback));
}

bool Port::setInputFormat(uint8_t mode, uint32_t deltaInterval, bool notify,
                          CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size =
      encodePortInputFormatSetup(id_, mode, deltaInterval, notify, message, sizeof(message));
  if (!enqueue(message, size, MessageType::PortInputFormatSingle, 2, mode, 0,
               std::move(callback))) {
    return false;
  }
  hasRequestedFormat_ = true;  // until the command fails, see Hub::completeCommand()
  requestedFormat_.portId = id_;
  requestedFormat_.mode = mode;
  requestedFormat_.deltaInterval = deltaInterval;
  requestedFormat_.notify = notify;
  return true;
}

bool Port::requestInputFormat(uint8_t mode, uint32_t deltaInterval, bool notify) {
  if (attached_ && hasRequestedFormat_ && requestedFormat_.mode == mode &&
      requestedFormat_.deltaInterval == deltaInterval && requestedFormat_.notify == notify) {
    return true;
  }
  return setInputFormat(mode, deltaInterval, notify);
}

bool Port::inputFormat(PortInputFormatMessage& out) const {
  if (!hasInputFormat_) return false;
  out = inputFormat_;
  return true;
}

bool Port::requestValue(CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size =
      encodePortInformationRequest(id_, PortInformationType::PortValue, message, sizeof(message));
  return enqueue(message, size, MessageType::PortValueSingle, 1, 0, 0, std::move(callback));
}

bool Port::writeDirectModeData(uint8_t mode, const uint8_t* data, size_t size,
                               CommandCallback callback, Startup startup) {
  uint8_t message[kSmallMessageCapacity];
  const size_t length = encodeWriteDirectModeData(id_, startup, Completion::CommandFeedback, mode,
                                                  data, size, message, sizeof(message));
  return enqueue(message, length, MessageType::PortOutputCommandFeedback, 1, 0, 0,
                 std::move(callback));
}

bool Port::writeLatestModeData(uint8_t mode, const uint8_t* data, size_t size, bool needsMode,
                               CommandCallback callback) {
  if (!attached_) return false;
  uint8_t message[kSmallMessageCapacity];
  const size_t length =
      encodeWriteDirectModeData(id_, Startup::ExecuteImmediately, Completion::CommandFeedback, mode,
                                data, size, message, sizeof(message));
  if (hub_->replaceOutputCommand(id_, message, length, callback)) return true;
  if (!enqueue(message, length, MessageType::PortOutputCommandFeedback, 1, 0, 0,
               std::move(callback))) {
    return false;
  }
  hub_->queue_[(hub_->queueHead_ + hub_->queueCount_ - 1) % Hub::kCommandQueueSize].needsMode =
      needsMode;
  return true;
}

bool Port::requestInformation(PortInformationType type, CommandCallback callback) {
  if (type == PortInformationType::PortValue) return requestValue(std::move(callback));
  uint8_t message[kSmallMessageCapacity];
  const size_t size = encodePortInformationRequest(id_, type, message, sizeof(message));
  return enqueue(message, size, MessageType::PortInformation, 2, static_cast<uint8_t>(type), 0,
                 std::move(callback));
}

bool Port::requestModeInformation(uint8_t mode, ModeInformationType type,
                                  CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size = encodePortModeInformationRequest(id_, mode, type, message, sizeof(message));
  return enqueue(message, size, MessageType::PortModeInformation, 3, mode,
                 static_cast<uint8_t>(type), std::move(callback));
}

}  // namespace lwp3
