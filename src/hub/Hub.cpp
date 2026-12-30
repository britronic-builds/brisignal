// SPDX-License-Identifier: GPL-3.0-only
#include "Hub.h"

#include "../devices/Device.h"

namespace lwp3 {

namespace {

// Whether a reply can be decoded. Feedback is decoded in handleReply().
bool isWellFormed(const MessageView& view) {
  switch (view.type) {
    case MessageType::HubProperties: {
      HubPropertyMessage message;
      return decodeHubProperty(view, message) == DecodeStatus::Ok;
    }
    case MessageType::HubAlerts: {
      HubAlertMessage message;
      return decodeHubAlert(view, message) == DecodeStatus::Ok;
    }
    case MessageType::PortInformation: {
      PortInformationMessage message;
      return decodePortInformation(view, message) == DecodeStatus::Ok;
    }
    case MessageType::PortModeInformation: {
      PortModeInformationMessage message;
      return decodePortModeInformation(view, message) == DecodeStatus::Ok;
    }
    case MessageType::PortValueSingle: {
      PortValueMessage message;
      return decodePortValue(view, message) == DecodeStatus::Ok;
    }
    case MessageType::PortValueCombined:
      return view.payload.size >= 4;  // 3.27.1.: port, 16 bit pointer, at least one value
    case MessageType::PortInputFormatSingle: {
      PortInputFormatMessage message;
      return decodePortInputFormat(view, message) == DecodeStatus::Ok;
    }
    default:
      return false;
  }
}

// Whether a command is addressed to a port. The key then starts with the port ID.
bool isPortReply(MessageType type) {
  switch (type) {
    case MessageType::PortInformation:
    case MessageType::PortModeInformation:
    case MessageType::PortValueSingle:
    case MessageType::PortInputFormatSingle:
    case MessageType::PortOutputCommandFeedback:
      return true;
    default:
      return false;
  }
}

}  // namespace

// --- Attached devices ---------------------------------------------------------------------

size_t Hub::portCount() const {
  size_t count = 0;
  for (const Port& port : ports_) count += port.attached_ ? 1 : 0;
  return count;
}

Port* Hub::portAt(size_t index) {
  for (Port& port : ports_) {
    if (port.attached_ && index-- == 0) return &port;
  }
  return nullptr;
}

Port* Hub::port(uint8_t portId) {
  for (Port& port : ports_) {
    if (port.attached_ && port.id_ == portId) return &port;
  }
  return nullptr;
}

Port* Hub::findPort(IoType type) {
  for (Port& port : ports_) {
    if (port.attached_ && port.ioType_ == type) return &port;
  }
  return nullptr;
}

void Hub::attach(const AttachedIoMessage& io) {
  Port* slot = port(io.portId);
  if (slot != nullptr && slot->ioType_ != io.ioType) {
    // Another device without a Detached message in between.
    detach(*slot);
    slot = nullptr;
  }
  for (Port& candidate : ports_) {
    if (slot == nullptr && !candidate.attached_) slot = &candidate;
  }
  if (slot == nullptr) return;  // more than kMaxPorts devices

  slot->hub_ = this;
  slot->id_ = io.portId;
  slot->attached_ = true;
  slot->ioType_ = io.ioType;
  slot->hardwareRevision_ = io.hardwareRevision;
  slot->softwareRevision_ = io.softwareRevision;
  slot->virtual_ = io.event == IoEvent::AttachedVirtual;
  slot->portIdA_ = io.portIdA;
  slot->portIdB_ = io.portIdB;
}

void Hub::detach(Port& port) {
  port.attached_ = false;  // refuses commands from here on
  cancelPortCommands(port.id_);
  if (port.announced_ && onDeviceDetached_) onDeviceDetached_(port);
  port.reset();
}

void Hub::announcePorts() {
  if (state_ != HubState::Ready || !onDeviceAttached_) return;
  for (Port& port : ports_) {
    if (!port.attached_ || port.announced_) continue;
    port.announced_ = true;
    onDeviceAttached_(port);
    if (state_ != HubState::Ready) return;  // disconnect() was called
  }
}

// --- Commands -----------------------------------------------------------------------------

bool Hub::firmwareVersion(Version& out) const {
  if (!hasFirmwareVersion_) return false;
  out = firmwareVersion_;
  return true;
}

bool Hub::pushPropertyRequest(HubProperty property, CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size =
      encodeHubProperty(property, HubPropertyOperation::RequestUpdate, message, sizeof(message));
  const Expectation expected = {
      MessageType::HubProperties,
      2,
      {static_cast<uint8_t>(property), static_cast<uint8_t>(HubPropertyOperation::Update)}};
  return push(message, size, expected, std::move(callback));
}

bool Hub::requestProperty(HubProperty property, CommandCallback callback) {
  return isReady() && pushPropertyRequest(property, std::move(callback));
}

bool Hub::enablePropertyUpdates(HubProperty property, bool enable, CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size = encodeHubProperty(
      property, enable ? HubPropertyOperation::EnableUpdates : HubPropertyOperation::DisableUpdates,
      message, sizeof(message));
  return send(message, size, std::move(callback));
}

bool Hub::onButton(ButtonCallback callback) {
  const bool enable = callback != nullptr;
  onButton_ = std::move(callback);
  return enablePropertyUpdates(HubProperty::Button, enable);
}

bool Hub::onBatteryLevel(BatteryLevelCallback callback) {
  const bool enable = callback != nullptr;
  onBatteryLevel_ = std::move(callback);
  return enablePropertyUpdates(HubProperty::BatteryVoltage, enable);
}

bool Hub::setName(const char* name, CommandCallback callback) {
  // 3.4.4.: "Set" has no answer, so the name is read again.
  if (queueCount_ + 2 > kCommandQueueSize) return false;
  uint8_t message[kSmallMessageCapacity];
  return send(message, encodeSetHubName(name, message, sizeof(message))) &&
         requestProperty(HubProperty::AdvertisingName, std::move(callback));
}

bool Hub::sendAction(HubAction action, CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  return send(message, encodeHubAction(action, message, sizeof(message)), std::move(callback));
}

bool Hub::requestAlert(HubAlert alert, CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size =
      encodeHubAlert(alert, HubAlertOperation::RequestUpdate, message, sizeof(message));
  const Expectation expected = {
      MessageType::HubAlerts,
      2,
      {static_cast<uint8_t>(alert), static_cast<uint8_t>(HubAlertOperation::Update)}};
  return enqueue(message, size, expected, std::move(callback));
}

bool Hub::enableAlertUpdates(HubAlert alert, bool enable, CommandCallback callback) {
  uint8_t message[kSmallMessageCapacity];
  const size_t size = encodeHubAlert(
      alert, enable ? HubAlertOperation::EnableUpdates : HubAlertOperation::DisableUpdates, message,
      sizeof(message));
  return send(message, size, std::move(callback));
}

bool Hub::send(const uint8_t* message, size_t size, CommandCallback callback) {
  return enqueue(message, size, Expectation(), std::move(callback));
}

bool Hub::enqueue(const uint8_t* message, size_t size, const Expectation& expected,
                  CommandCallback callback) {
  return isReady() && push(message, size, expected, std::move(callback));
}

bool Hub::push(const uint8_t* message, size_t size, const Expectation& expected,
               CommandCallback callback) {
  if (message == nullptr || size == 0 || size > kMaxCommandSize) return false;
  if (queueCount_ == kCommandQueueSize) return false;
  Command& command = queue_[(queueHead_ + queueCount_) % kCommandQueueSize];
  memcpy(command.message, message, size);
  command.size = static_cast<uint8_t>(size);
  command.expected = expected;
  command.needsMode = false;
  command.callback = std::move(callback);
  ++queueCount_;
  return true;
}

bool Hub::replaceOutputCommand(uint8_t portId, const uint8_t* message, size_t size,
                               CommandCallback& callback) {
  // Length, hub ID, message type, port ID, startup and completion, sub command, mode (3.34.)
  constexpr size_t kHeaderSize = 7;
  if (!isReady() || size < kHeaderSize) return false;
  for (size_t i = queueCount_; i-- > (headSent_ ? 1u : 0u);) {
    Command& command = queue_[(queueHead_ + i) % kCommandQueueSize];
    if (!isPortReply(command.expected.type) || command.expected.key[0] != portId) continue;
    if (command.callback || command.size != size ||
        memcmp(command.message, message, kHeaderSize) != 0) {
      return false;
    }
    memcpy(command.message, message, size);
    command.callback = std::move(callback);
    if (i == 0) headStarted_ = false;  // the new command gets the full time
    return true;
  }
  return false;
}

void Hub::completeCommand(const CommandResult& result) {
  const Expectation& expected = queue_[queueHead_].expected;
  const uint8_t portId = expected.key[0];
  const bool modeFailed = !result.ok() && expected.type == MessageType::PortInputFormatSingle;
  if (modeFailed) {
    Port* source = port(portId);
    if (source != nullptr) source->hasRequestedFormat_ = false;
  }
  // Removed from the queue first, because the callback may queue further commands.
  CommandCallback callback = std::move(queue_[queueHead_].callback);
  queue_[queueHead_].callback = nullptr;
  queueHead_ = (queueHead_ + 1) % kCommandQueueSize;
  --queueCount_;
  headStarted_ = false;
  headSent_ = false;
  if (callback) callback(result);
  if (modeFailed) cancelModeCommands(portId, result);
}

void Hub::cancelCommand(size_t index, const CommandResult& result) {
  if (index == 0) {
    completeCommand(result);
    return;
  }
  CommandCallback callback = std::move(queue_[(queueHead_ + index) % kCommandQueueSize].callback);
  for (size_t k = index; k + 1 < queueCount_; ++k) {
    queue_[(queueHead_ + k) % kCommandQueueSize] =
        std::move(queue_[(queueHead_ + k + 1) % kCommandQueueSize]);
  }
  --queueCount_;
  queue_[(queueHead_ + queueCount_) % kCommandQueueSize].callback = nullptr;
  if (callback) callback(result);
}

void Hub::cancelModeCommands(uint8_t portId, const CommandResult& result) {
  for (size_t i = 0; i < queueCount_;) {
    const Command& command = queue_[(queueHead_ + i) % kCommandQueueSize];
    const bool samePort = isPortReply(command.expected.type) && command.expected.key[0] == portId;
    // The commands behind the next selection of a mode rely on that one.
    if (samePort && command.expected.type == MessageType::PortInputFormatSingle) return;
    if (samePort && command.needsMode) {
      cancelCommand(i, result);
    } else {
      ++i;
    }
  }
}

void Hub::cancelPortCommands(uint8_t portId) {
  const auto belongsToPort = [portId](const Expectation& expected) {
    return isPortReply(expected.type) && expected.key[0] == portId;
  };
  CommandResult result;
  result.status = CommandStatus::Detached;
  for (size_t i = 0; i < queueCount_;) {
    if (!belongsToPort(queue_[(queueHead_ + i) % kCommandQueueSize].expected)) {
      ++i;
      continue;
    }
    cancelCommand(i, result);
  }
}

void Hub::update(uint32_t now, const SentCallback& onSent) {
  if (state_ != HubState::Initializing && state_ != HubState::Ready) return;

  if (queueCount_ > 0 && headStarted_ && now - headStartedAt_ >= kCommandTimeoutMs) {
    CommandResult result;
    result.status = CommandStatus::Timeout;
    completeCommand(result);
  }

  // Commands without an answer leave room for the next one, but only one is written per call.
  if (queueCount_ == 0 || headSent_) return;
  if (state_ != HubState::Initializing && state_ != HubState::Ready) return;
  Command& command = queue_[queueHead_];
  if (!headStarted_) {
    headStarted_ = true;
    headStartedAt_ = now;
  }
  // If the BLE stack is busy, the next call tries again until the time is over.
  if (!transport_->write(connection_, command.message, command.size)) return;
  headSent_ = true;
  if (onSent) onSent(*this, command.message, command.size);
  if (command.expected.keySize == 0) completeCommand(CommandResult());
}

bool Hub::matches(const Expectation& expected, const MessageView& view) const {
  if (expected.keySize == 0) return false;
  MessageType type = view.type;
  // 3.20.: a port in combined mode answers a value request with another message.
  if (type == MessageType::PortValueCombined) type = MessageType::PortValueSingle;
  return type == expected.type && view.payload.size >= expected.keySize &&
         memcmp(view.payload.data, expected.key, expected.keySize) == 0;
}

void Hub::handleReply(const MessageView& view) {
  if (queueCount_ == 0 || !headSent_) return;
  const Command& command = queue_[queueHead_];

  GenericErrorMessage error;
  if (decodeGenericError(view, error) == DecodeStatus::Ok) {
    MessageView sent;
    if (error.code == ErrorCode::Ack ||
        parseMessage(command.message, command.size, sent) != DecodeStatus::Ok ||
        sent.type != error.command) {
      return;
    }
    CommandResult result;
    result.status = CommandStatus::Error;
    result.error = error.code;
    result.reply = &view;
    completeCommand(result);
    return;
  }

  CommandResult result;
  result.reply = &view;
  PortFeedbackMessage feedback;
  if (decodePortFeedback(view, feedback) == DecodeStatus::Ok) {
    // 3.38.1.: one message can contain several ports.
    if (command.expected.type != MessageType::PortOutputCommandFeedback) return;
    for (size_t i = 0; i < feedback.count(); ++i) {
      const PortFeedback entry = feedback.at(i);
      if (entry.portId != command.expected.key[0]) continue;
      // 4.2.: "Idle + discarded" without "completed" means that nothing was executed. Together
      // with another state, "discarded" refers to an earlier command.
      if (entry.has(PortFeedbackFlag::Discarded) && entry.has(PortFeedbackFlag::Idle) &&
          !entry.has(PortFeedbackFlag::Completed)) {
        result.status = CommandStatus::Discarded;
      }
      completeCommand(result);
      return;
    }
    return;
  }

  // A malformed reply is ignored, like everywhere else.
  if (matches(command.expected, view) && isWellFormed(view)) completeCommand(result);
}

// --- Received messages --------------------------------------------------------------------

void Hub::onMessage(const uint8_t* data, size_t size) {
  if (state_ != HubState::Initializing && state_ != HubState::Ready) return;
  MessageView view;
  if (parseMessage(data, size, view) != DecodeStatus::Ok) return;

  switch (view.type) {
    case MessageType::HubProperties:
      handleProperty(view);
      break;
    case MessageType::HubActions: {
      HubActionMessage action;
      if (onAction_ && decodeHubAction(view, action) == DecodeStatus::Ok) onAction_(*this, action);
      break;
    }
    case MessageType::HubAlerts: {
      HubAlertMessage alert;
      if (onAlert_ && decodeHubAlert(view, alert) == DecodeStatus::Ok &&
          alert.operation == HubAlertOperation::Update) {
        onAlert_(*this, alert);
      }
      break;
    }
    case MessageType::HubAttachedIo:
      handleAttachedIo(view);
      break;
    case MessageType::GenericError: {
      GenericErrorMessage error;
      if (onError_ && decodeGenericError(view, error) == DecodeStatus::Ok) onError_(*this, error);
      break;
    }
    case MessageType::PortValueSingle: {
      // 3.26. allows values of several ports in one message, but the boundaries are only
      // known with the value formats. The message is taken as the value of one port.
      PortValueMessage value;
      if (decodePortValue(view, value) != DecodeStatus::Ok) break;
      Port* source = port(value.portId);
      if (source == nullptr) break;
      if (source->device_ != nullptr) source->device_->handleValue(value.value);
      if (source->onValue_) source->onValue_(*source, value.value);
      break;
    }
    case MessageType::PortInputFormatSingle: {
      PortInputFormatMessage format;
      if (decodePortInputFormat(view, format) != DecodeStatus::Ok) break;
      Port* source = port(format.portId);
      if (source == nullptr) break;
      source->inputFormat_ = format;
      source->hasInputFormat_ = true;
      break;
    }
    case MessageType::PortOutputCommandFeedback: {
      PortFeedbackMessage feedback;
      if (decodePortFeedback(view, feedback) != DecodeStatus::Ok) break;
      for (size_t i = 0; i < feedback.count(); ++i) {
        const PortFeedback entry = feedback.at(i);
        Port* source = port(entry.portId);
        if (source != nullptr && source->onFeedback_) source->onFeedback_(*source, entry);
      }
      break;
    }
    default:
      break;
  }

  // A callback may have called disconnect().
  if (state_ != HubState::Initializing && state_ != HubState::Ready) return;
  handleReply(view);
}

void Hub::handleProperty(const MessageView& view) {
  HubPropertyMessage property;
  if (decodeHubProperty(view, property) != DecodeStatus::Ok ||
      property.operation != HubPropertyOperation::Update) {
    return;
  }
  uint8_t number;
  bool buttonChanged = false;
  bool batteryChanged = false;
  switch (property.property) {
    case HubProperty::AdvertisingName: {
      char name[sizeof(name_)];
      if (property.value.getString(name, sizeof(name))) memcpy(name_, name, sizeof(name_));
      break;
    }
    case HubProperty::FwVersion:
      hasFirmwareVersion_ = property.getVersion(firmwareVersion_) || hasFirmwareVersion_;
      break;
    case HubProperty::BatteryVoltage:
      if (!property.value.getUInt8(0, number)) break;
      batteryChanged = batteryLevel_ != number;
      batteryLevel_ = number;
      break;
    case HubProperty::Button:
      if (!property.value.getUInt8(0, number)) break;
      buttonChanged = buttonPressed_ != (number != 0);
      buttonPressed_ = number != 0;
      break;
    case HubProperty::SystemTypeId:
      if (property.value.getUInt8(0, number)) kind_ = static_cast<HubKind>(number);
      break;
    default:
      break;
  }
  if (onProperty_) onProperty_(*this, property);
  if (buttonChanged && onButton_) onButton_(*this, buttonPressed_);
  if (batteryChanged && onBatteryLevel_) onBatteryLevel_(*this, batteryLevel_);
}

void Hub::handleAttachedIo(const MessageView& view) {
  AttachedIoMessage io;
  if (decodeAttachedIo(view, io) != DecodeStatus::Ok) return;
  if (io.event == IoEvent::Detached) {
    Port* detached = port(io.portId);
    if (detached != nullptr) detach(*detached);
    return;
  }
  attach(io);
  announcePorts();
}

// --- Connection ---------------------------------------------------------------------------

void Hub::open(Transport& transport, ConnectionId connection, const BleAddress& address) {
  transport_ = &transport;
  connection_ = connection;
  address_ = address;
  state_ = HubState::Connecting;
}

void Hub::setAdvertisedData(HubKind kind, const char* name) {
  kind_ = kind;
  size_t length = 0;
  while (length < kMaxHubNameLength && name[length] != '\0') ++length;
  memcpy(name_, name, length);
  name_[length] = '\0';
}

void Hub::initialize(HubProperty property) {
  // An unanswered request does not prevent the hub from becoming ready.
  const bool queued = pushPropertyRequest(property, [this](const CommandResult& result) {
    if (result.status == CommandStatus::Disconnected) return;
    if (--pendingInit_ == 0) state_ = HubState::Ready;
  });
  if (queued) ++pendingInit_;
}

void Hub::onLinkUp() {
  state_ = HubState::Initializing;
  initialize(HubProperty::AdvertisingName);
  initialize(HubProperty::SystemTypeId);
  initialize(HubProperty::FwVersion);
  initialize(HubProperty::BatteryVoltage);
}

void Hub::disconnect() {
  if (state_ == HubState::Disconnected || state_ == HubState::Closing) return;
  state_ = HubState::Closing;
  transport_->disconnect(connection_);
}

void Hub::close() {
  state_ = HubState::Closing;  // the callbacks cannot queue further commands
  CommandResult result;
  result.status = CommandStatus::Disconnected;
  while (queueCount_ > 0) completeCommand(result);
}

void Hub::reset() {
  for (Port& port : ports_) port.reset();
  onDeviceAttached_ = nullptr;
  onDeviceDetached_ = nullptr;
  onProperty_ = nullptr;
  onAction_ = nullptr;
  onAlert_ = nullptr;
  onError_ = nullptr;
  onButton_ = nullptr;
  onBatteryLevel_ = nullptr;
  connection_ = kInvalidConnection;
  address_ = BleAddress();
  kind_ = HubKind();
  name_[0] = '\0';
  hasFirmwareVersion_ = false;
  batteryLevel_ = -1;
  buttonPressed_ = false;
  pendingInit_ = 0;
  state_ = HubState::Disconnected;
}

}  // namespace lwp3
