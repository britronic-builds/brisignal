// SPDX-License-Identifier: GPL-3.0-only
#include "MessageText.h"

#include <stdarg.h>
#include <stdio.h>

#include "../protocol/Advertising.h"
#include "../protocol/Decoder.h"

namespace lwp3 {

namespace {

class Text {
 public:
  Text(char* out, size_t capacity) : out_(out), capacity_(capacity) {
    if (capacity_ > 0) out_[0] = '\0';
  }

  __attribute__((format(printf, 2, 3))) void add(const char* format, ...) {
    if (length_ + 1 >= capacity_) return;
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(out_ + length_, capacity_ - length_, format, args);
    va_end(args);
    if (count > 0) length_ += static_cast<size_t>(count);
    if (length_ >= capacity_) length_ = capacity_ - 1;
  }

  // Name, or the number if there is none.
  void addName(const char* name, unsigned value) {
    if (name != nullptr) {
      add("%s", name);
    } else {
      add("0x%02X", value);
    }
  }

  void addHex(const ByteView& view) {
    for (size_t i = 0; i < view.size; ++i) add(i == 0 ? "%02X" : " %02X", view.data[i]);
  }

  // Characters that are not printable are replaced, because the bytes come from a device.
  void addText(const ByteView& view) {
    add("\"");
    for (size_t i = 0; i < view.size && view.data[i] != 0; ++i) {
      const uint8_t c = view.data[i];
      add("%c", c >= 0x20 && c < 0x7F ? c : '?');
    }
    add("\"");
  }

  void addVersion(const Version& version) {
    add("%u.%u.%02u.%04u", version.majorVersion, version.minorVersion, version.bugfix,
        version.build);
  }

  size_t length() const { return length_; }

 private:
  char* out_;
  size_t capacity_;
  size_t length_ = 0;
};

const char* actionName(HubAction action) {
  switch (action) {
    case HubAction::SwitchOff:
      return "switch off";
    case HubAction::Disconnect:
      return "disconnect";
    case HubAction::VccPortControlOn:
      return "VCC port control on";
    case HubAction::VccPortControlOff:
      return "VCC port control off";
    case HubAction::ActivateBusyIndication:
      return "activate busy indication";
    case HubAction::ResetBusyIndication:
      return "reset busy indication";
    case HubAction::Reboot:
      return "reboot";
    case HubAction::SoftReset:
      return "soft reset";
    case HubAction::WillSwitchOff:
      return "will switch off";
    case HubAction::WillDisconnect:
      return "will disconnect";
    case HubAction::WillGoIntoBootMode:
      return "will go into boot mode";
    case HubAction::WillReboot:
      return "will reboot";
    case HubAction::WillSoftReset:
      return "will soft reset";
  }
  return nullptr;
}

const char* alertName(HubAlert alert) {
  switch (alert) {
    case HubAlert::LowVoltage:
      return "low voltage";
    case HubAlert::HighCurrent:
      return "high current";
    case HubAlert::LowSignalStrength:
      return "low signal strength";
    case HubAlert::OverPower:
      return "over power";
    case HubAlert::GyroBusy:
      return "gyro busy";
    case HubAlert::BatteryFault:
      return "battery fault";
    case HubAlert::TemperatureTooHigh:
      return "temperature too high";
  }
  return nullptr;
}

const char* modeInformationName(ModeInformationType type) {
  switch (type) {
    case ModeInformationType::Name:
      return "name";
    case ModeInformationType::Raw:
      return "raw";
    case ModeInformationType::Percent:
      return "percent";
    case ModeInformationType::Si:
      return "SI";
    case ModeInformationType::Symbol:
      return "symbol";
    case ModeInformationType::Mapping:
      return "mapping";
    case ModeInformationType::MotorBias:
      return "motor bias";
    case ModeInformationType::CapabilityBits:
      return "capability bits";
    case ModeInformationType::ValueFormat:
      return "value format";
  }
  return nullptr;
}

DecodeStatus addProperty(Text& text, const MessageView& view) {
  HubPropertyMessage message;
  const DecodeStatus status = decodeHubProperty(view, message);
  if (status != DecodeStatus::Ok) return status;
  text.addName(hubPropertyName(message.property), static_cast<unsigned>(message.property));
  switch (message.operation) {
    case HubPropertyOperation::Set:
      text.add(" set");
      break;
    case HubPropertyOperation::EnableUpdates:
      text.add(" enable updates");
      break;
    case HubPropertyOperation::DisableUpdates:
      text.add(" disable updates");
      break;
    case HubPropertyOperation::Reset:
      text.add(" reset");
      break;
    case HubPropertyOperation::RequestUpdate:
      text.add(" request");
      break;
    case HubPropertyOperation::Update:
      break;
    default:
      text.add(" operation 0x%02X", static_cast<unsigned>(message.operation));
  }
  if (message.value.size == 0) return DecodeStatus::Ok;
  text.add(" = ");

  Version version;
  uint8_t u8;
  int8_t i8;
  uint16_t u16;
  switch (message.property) {
    case HubProperty::AdvertisingName:
    case HubProperty::ManufacturerName:
    case HubProperty::RadioFirmwareVersion:
      text.addText(message.value);
      return DecodeStatus::Ok;
    case HubProperty::FwVersion:
    case HubProperty::HwVersion:
      if (!message.getVersion(version)) break;
      text.addVersion(version);
      return DecodeStatus::Ok;
    case HubProperty::LwpVersion:
      if (!message.value.getUInt16(0, u16)) break;
      text.add("%u.%02u", decodeLwpVersion(u16).majorVersion, decodeLwpVersion(u16).minorVersion);
      return DecodeStatus::Ok;
    case HubProperty::Rssi:
      if (!message.value.getInt8(0, i8)) break;
      text.add("%d dBm", i8);
      return DecodeStatus::Ok;
    case HubProperty::BatteryVoltage:
      if (!message.value.getUInt8(0, u8)) break;
      text.add("%u %%", u8);
      return DecodeStatus::Ok;
    case HubProperty::SystemTypeId:
      if (!message.value.getUInt8(0, u8)) break;
      text.addName(hubKindName(static_cast<HubKind>(u8)), u8);
      return DecodeStatus::Ok;
    default:
      break;
  }
  text.addHex(message.value);
  return DecodeStatus::Ok;
}

DecodeStatus addAttachedIo(Text& text, const MessageView& view) {
  AttachedIoMessage message;
  const DecodeStatus status = decodeAttachedIo(view, message);
  if (status != DecodeStatus::Ok) return status;
  text.add("port %u ", message.portId);
  if (message.event == IoEvent::Detached) {
    text.add("detached");
    return status;
  }
  text.add("attached: ");
  text.addName(ioTypeName(message.ioType), static_cast<unsigned>(message.ioType));
  text.add(" (0x%04X)", static_cast<unsigned>(message.ioType));
  if (message.event == IoEvent::AttachedVirtual) {
    text.add(", virtual, ports %u and %u", message.portIdA, message.portIdB);
    return status;
  }
  text.add(", hardware ");
  text.addVersion(message.hardwareRevision);
  text.add(", software ");
  text.addVersion(message.softwareRevision);
  return status;
}

DecodeStatus addPortInformation(Text& text, const MessageView& view) {
  PortInformationMessage message;
  const DecodeStatus status = decodePortInformation(view, message);
  if (status != DecodeStatus::Ok) return status;
  text.add("port %u ", message.portId);
  if (message.type == PortInformationType::PossibleModeCombinations) {
    text.add("mode combinations");
    for (size_t i = 0; i < message.combinationCount; ++i) {
      text.add(" 0x%04X", message.combinations[i]);
    }
    return status;
  }
  text.add("capabilities 0x%02X, %u modes, input 0x%04X, output 0x%04X", message.capabilities,
           message.modeCount, message.inputModes, message.outputModes);
  return status;
}

DecodeStatus addModeInformation(Text& text, const MessageView& view) {
  PortModeInformationMessage message;
  const DecodeStatus status = decodePortModeInformation(view, message);
  if (status != DecodeStatus::Ok) return status;
  text.add("port %u mode %u %s ", message.portId, message.mode, modeInformationName(message.type));
  ByteView name;
  switch (message.type) {
    case ModeInformationType::Name:
    case ModeInformationType::Symbol:
      name.data = view.payload.data + 3;
      name.size = view.payload.size - 3;
      text.addText(name);
      break;
    case ModeInformationType::Raw:
    case ModeInformationType::Percent:
    case ModeInformationType::Si:
      text.add("%g..%g", static_cast<double>(message.range.min),
               static_cast<double>(message.range.max));
      break;
    case ModeInformationType::Mapping:
      text.add("input 0x%02X, output 0x%02X", message.inputMapping, message.outputMapping);
      break;
    case ModeInformationType::MotorBias:
      text.add("%u %%", message.motorBias);
      break;
    case ModeInformationType::CapabilityBits:
      name.data = message.capabilityBits;
      name.size = sizeof(message.capabilityBits);
      text.addHex(name);
      break;
    case ModeInformationType::ValueFormat: {
      static const char* const kTypes[] = {"8 bit", "16 bit", "32 bit", "float"};
      const auto type = static_cast<unsigned>(message.valueFormat.datasetType);
      text.add("%u x ", message.valueFormat.datasetCount);
      text.addName(type < 4 ? kTypes[type] : nullptr, type);
      text.add(", %u figures, %u decimals", message.valueFormat.figures,
               message.valueFormat.decimals);
      break;
    }
  }
  return status;
}

DecodeStatus addFeedback(Text& text, const MessageView& view) {
  PortFeedbackMessage message;
  const DecodeStatus status = decodePortFeedback(view, message);
  if (status != DecodeStatus::Ok) return status;
  for (size_t i = 0; i < message.count(); ++i) {
    const PortFeedback feedback = message.at(i);
    text.add(i == 0 ? "port %u:" : "; port %u:", feedback.portId);
    if (feedback.has(PortFeedbackFlag::InProgress)) text.add(" in-progress");
    if (feedback.has(PortFeedbackFlag::Completed)) text.add(" completed");
    if (feedback.has(PortFeedbackFlag::Discarded)) text.add(" discarded");
    if (feedback.has(PortFeedbackFlag::Idle)) text.add(" idle");
    if (feedback.has(PortFeedbackFlag::BusyFull)) text.add(" busy/full");
  }
  return status;
}

DecodeStatus addContent(Text& text, const MessageView& view) {
  DecodeStatus status;
  switch (view.type) {
    case MessageType::HubProperties:
      return addProperty(text, view);
    case MessageType::HubActions: {
      HubActionMessage message;
      status = decodeHubAction(view, message);
      if (status == DecodeStatus::Ok) {
        text.addName(actionName(message.action), static_cast<unsigned>(message.action));
      }
      return status;
    }
    case MessageType::HubAlerts: {
      HubAlertMessage message;
      status = decodeHubAlert(view, message);
      if (status != DecodeStatus::Ok) return status;
      text.addName(alertName(message.alert), static_cast<unsigned>(message.alert));
      if (message.operation == HubAlertOperation::Update) {
        text.add(message.active ? " = ALERT" : " = OK");
      } else {
        text.add(" operation 0x%02X", static_cast<unsigned>(message.operation));
      }
      return status;
    }
    case MessageType::HubAttachedIo:
      return addAttachedIo(text, view);
    case MessageType::GenericError: {
      GenericErrorMessage message;
      status = decodeGenericError(view, message);
      if (status != DecodeStatus::Ok) return status;
      text.addName(errorCodeName(message.code), static_cast<unsigned>(message.code));
      text.add(" for ");
      text.addName(messageTypeName(message.command), static_cast<unsigned>(message.command));
      return status;
    }
    case MessageType::PortInformation:
      return addPortInformation(text, view);
    case MessageType::PortModeInformation:
      return addModeInformation(text, view);
    case MessageType::PortValueSingle: {
      PortValueMessage message;
      status = decodePortValue(view, message);
      if (status != DecodeStatus::Ok) return status;
      text.add("port %u = ", message.portId);
      text.addHex(message.value);
      return status;
    }
    case MessageType::PortInputFormatSingle: {
      PortInputFormatMessage message;
      status = decodePortInputFormat(view, message);
      if (status != DecodeStatus::Ok) return status;
      text.add("port %u mode %u, delta %lu, notify %s", message.portId, message.mode,
               static_cast<unsigned long>(message.deltaInterval), message.notify ? "on" : "off");
      return status;
    }
    case MessageType::PortOutputCommandFeedback:
      return addFeedback(text, view);
    default:
      text.addHex(view.payload);
      return DecodeStatus::Ok;
  }
}

}  // namespace

const char* messageTypeName(MessageType type) {
  switch (type) {
    case MessageType::HubProperties:
      return "Hub Properties";
    case MessageType::HubActions:
      return "Hub Actions";
    case MessageType::HubAlerts:
      return "Hub Alerts";
    case MessageType::HubAttachedIo:
      return "Hub Attached I/O";
    case MessageType::GenericError:
      return "Generic Error";
    case MessageType::HwNetworkCommands:
      return "H/W Network Commands";
    case MessageType::FwUpdateGoIntoBootMode:
      return "Go Into Boot Mode";
    case MessageType::HubCommand:
      return "Hub Command";
    case MessageType::InitiateBtcDiscoverable:
      return "Initiate BTC Discoverable";
    case MessageType::InitiateBleAdvertising:
      return "Initiate BLE Advertising";
    case MessageType::PortInformationRequest:
      return "Port Information Request";
    case MessageType::PortModeInformationRequest:
      return "Port Mode Information Request";
    case MessageType::PortInputFormatSetupSingle:
      return "Port Input Format Setup";
    case MessageType::PortInputFormatSetupCombined:
      return "Port Input Format Setup (Combined)";
    case MessageType::PortInformation:
      return "Port Information";
    case MessageType::PortModeInformation:
      return "Port Mode Information";
    case MessageType::PortValueSingle:
      return "Port Value";
    case MessageType::PortValueCombined:
      return "Port Value (Combined)";
    case MessageType::PortInputFormatSingle:
      return "Port Input Format";
    case MessageType::PortInputFormatCombined:
      return "Port Input Format (Combined)";
    case MessageType::VirtualPortSetup:
      return "Virtual Port Setup";
    case MessageType::PortOutputCommand:
      return "Port Output Command";
    case MessageType::PortOutputCommandFeedback:
      return "Port Output Command Feedback";
  }
  return nullptr;
}

const char* ioTypeName(IoType type) {
  switch (type) {
    case IoType::Motor:
      return "Motor";
    case IoType::TrainMotor:
      return "Train Motor";
    case IoType::Button:
      return "Button";
    case IoType::Voltage:
      return "Voltage";
    case IoType::Current:
      return "Current";
    case IoType::PiezoTone:
      return "Piezo Tone";
    case IoType::RgbLight:
      return "RGB Light";
    case IoType::ExternalTiltSensor:
      return "External Tilt Sensor";
    case IoType::MotionSensor:
      return "Motion Sensor";
    case IoType::VisionSensor:
      return "Vision Sensor";
    case IoType::ExternalMotorWithTacho:
      return "External Motor with Tacho";
    case IoType::InternalMotorWithTacho:
      return "Internal Motor with Tacho";
    case IoType::InternalTilt:
      return "Internal Tilt";
    case IoType::Light:
      return "Light";
    case IoType::DuploTrainMotor:
      return "Duplo Train Motor";
    case IoType::DuploTrainSpeaker:
      return "Duplo Train Speaker";
    case IoType::DuploTrainColorSensor:
      return "Duplo Train Color Sensor";
    case IoType::DuploTrainSpeedometer:
      return "Duplo Train Speedometer";
    case IoType::RemoteButtons:
      return "Remote Buttons";
    case IoType::RemoteRssi:
      return "Remote RSSI";
  }
  return nullptr;
}

const char* hubPropertyName(HubProperty property) {
  switch (property) {
    case HubProperty::AdvertisingName:
      return "name";
    case HubProperty::Button:
      return "button";
    case HubProperty::FwVersion:
      return "firmware version";
    case HubProperty::HwVersion:
      return "hardware version";
    case HubProperty::Rssi:
      return "RSSI";
    case HubProperty::BatteryVoltage:
      return "battery";
    case HubProperty::BatteryType:
      return "battery type";
    case HubProperty::ManufacturerName:
      return "manufacturer";
    case HubProperty::RadioFirmwareVersion:
      return "radio firmware version";
    case HubProperty::LwpVersion:
      return "LWP version";
    case HubProperty::SystemTypeId:
      return "system type";
    case HubProperty::HwNetworkId:
      return "network ID";
    case HubProperty::PrimaryMacAddress:
      return "primary MAC address";
    case HubProperty::SecondaryMacAddress:
      return "secondary MAC address";
    case HubProperty::HwNetworkFamily:
      return "network family";
    case HubProperty::BatteryChargingStatus:
      return "battery charging status";
    case HubProperty::BatteryChargeVoltagePresent:
      return "charge voltage present";
    case HubProperty::SpeakerVolume:
      return "speaker volume";
    case HubProperty::BimVersion:
      return "BIM version";
    case HubProperty::RemainingChargeTime:
      return "remaining charge time";
    case HubProperty::BatteryTemperature:
      return "battery temperature";
    case HubProperty::ChargerMaxCurrent:
      return "charger maximum current";
    case HubProperty::VariantId:
      return "variant ID";
    case HubProperty::BatteryVoltageMillivolts:
      return "battery voltage";
    case HubProperty::BatteryCurrentMilliamps:
      return "battery current";
  }
  return nullptr;
}

const char* errorCodeName(ErrorCode code) {
  switch (code) {
    case ErrorCode::Ack:
      return "ACK";
    case ErrorCode::Nack:
      return "NACK";
    case ErrorCode::BufferOverflow:
      return "buffer overflow";
    case ErrorCode::Timeout:
      return "timeout";
    case ErrorCode::CommandNotRecognized:
      return "command not recognized";
    case ErrorCode::InvalidUse:
      return "invalid use";
    case ErrorCode::Overcurrent:
      return "overcurrent";
    case ErrorCode::InternalError:
      return "internal error";
  }
  return nullptr;
}

const char* decodeStatusName(DecodeStatus status) {
  switch (status) {
    case DecodeStatus::Ok:
      return "ok";
    case DecodeStatus::Truncated:
      return "truncated";
    case DecodeStatus::InvalidLength:
      return "invalid length";
    case DecodeStatus::WrongType:
      return "wrong type";
    case DecodeStatus::InvalidValue:
      return "invalid value";
  }
  return "unknown";
}

size_t formatHex(const uint8_t* data, size_t size, char* out, size_t capacity) {
  Text text(out, capacity);
  ByteView view;
  view.data = data;
  view.size = data != nullptr ? size : 0;
  text.addHex(view);
  return text.length();
}

size_t formatMessage(const uint8_t* data, size_t size, char* out, size_t capacity) {
  Text text(out, capacity);
  MessageView view;
  DecodeStatus status = parseMessage(data, size, view);
  if (status != DecodeStatus::Ok) {
    unsigned length = 0;
    if (data != nullptr && size > 0) length = data[0];
    if (length >= 0x80 && size > 1) length = (length & 0x7F) | (data[1] << 7);  // 3.2.
    text.add("INVALID MESSAGE: %s, %u bytes received, length field %u", decodeStatusName(status),
             static_cast<unsigned>(size), length);
    return text.length();
  }
  text.addName(messageTypeName(view.type), static_cast<unsigned>(view.type));
  text.add(": ");
  status = addContent(text, view);
  if (status != DecodeStatus::Ok) text.add("NOT DECODED: %s", decodeStatusName(status));
  return text.length();
}

}  // namespace lwp3
