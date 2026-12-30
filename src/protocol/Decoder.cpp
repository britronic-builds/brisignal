// SPDX-License-Identifier: GPL-3.0-only
#include "Decoder.h"

namespace lwp3 {

namespace {

DecodeStatus check(const MessageView& message, MessageType type, size_t minPayloadSize) {
  if (message.type != type) return DecodeStatus::WrongType;
  if (message.payload.size < minPayloadSize) return DecodeStatus::Truncated;
  return DecodeStatus::Ok;
}

ByteView skip(const ByteView& view, size_t count) {
  ByteView rest;
  rest.data = view.data + count;
  rest.size = view.size - count;
  return rest;
}

// `digits` is the number of BCD digits.
uint16_t fromBcd(uint32_t value, int digits) {
  uint16_t result = 0;
  for (int i = digits - 1; i >= 0; --i) {
    result = static_cast<uint16_t>(result * 10 + ((value >> (4 * i)) & 0x0F));
  }
  return result;
}

}  // namespace

Version decodeVersion(uint32_t raw) {
  Version version;
  version.majorVersion = static_cast<uint8_t>((raw >> 28) & 0x07);
  version.minorVersion = static_cast<uint8_t>((raw >> 24) & 0x0F);
  version.bugfix = static_cast<uint8_t>(fromBcd(raw >> 16, 2));
  version.build = fromBcd(raw, 4);
  return version;
}

LwpVersion decodeLwpVersion(uint16_t raw) {
  LwpVersion version;
  version.majorVersion = static_cast<uint8_t>(fromBcd(raw >> 8, 2));
  version.minorVersion = static_cast<uint8_t>(fromBcd(raw, 2));
  return version;
}

bool HubPropertyMessage::getVersion(Version& out) const {
  uint32_t raw;
  if (!value.getUInt32(0, raw)) return false;
  out = decodeVersion(raw);
  return true;
}

DecodeStatus decodeHubProperty(const MessageView& message, HubPropertyMessage& out) {
  const DecodeStatus status = check(message, MessageType::HubProperties, 2);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out.property = static_cast<HubProperty>(p[0]);
  out.operation = static_cast<HubPropertyOperation>(p[1]);
  out.value = skip(message.payload, 2);
  // 3.4.5.: every property has a payload of at least one byte
  if (out.operation == HubPropertyOperation::Update && out.value.size == 0) {
    return DecodeStatus::Truncated;
  }
  return DecodeStatus::Ok;
}

DecodeStatus decodeHubAction(const MessageView& message, HubActionMessage& out) {
  const DecodeStatus status = check(message, MessageType::HubActions, 1);
  if (status != DecodeStatus::Ok) return status;
  out.action = static_cast<HubAction>(message.payload.data[0]);
  return DecodeStatus::Ok;
}

DecodeStatus decodeHubAlert(const MessageView& message, HubAlertMessage& out) {
  const DecodeStatus status = check(message, MessageType::HubAlerts, 2);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out.alert = static_cast<HubAlert>(p[0]);
  out.operation = static_cast<HubAlertOperation>(p[1]);
  out.active = false;
  if (out.operation == HubAlertOperation::Update) {
    // 3.6.4. describes the payload as upstream. (The message sizes in 3.6. are listed the
    // other way round.)
    if (message.payload.size < 3) return DecodeStatus::Truncated;
    out.active = p[2] != 0x00;  // 0x00 = status OK, 0xFF = alert
  }
  return DecodeStatus::Ok;
}

DecodeStatus decodeAttachedIo(const MessageView& message, AttachedIoMessage& out) {
  const DecodeStatus status = check(message, MessageType::HubAttachedIo, 2);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out = AttachedIoMessage();
  out.portId = p[0];
  out.event = static_cast<IoEvent>(p[1]);
  switch (out.event) {
    case IoEvent::Detached:
      return DecodeStatus::Ok;
    case IoEvent::Attached:
      if (message.payload.size < 12) return DecodeStatus::Truncated;
      out.ioType = static_cast<IoType>(readUInt16(p + 2));
      out.hardwareRevision = decodeVersion(readUInt32(p + 4));
      out.softwareRevision = decodeVersion(readUInt32(p + 8));
      return DecodeStatus::Ok;
    case IoEvent::AttachedVirtual:
      if (message.payload.size < 6) return DecodeStatus::Truncated;
      out.ioType = static_cast<IoType>(readUInt16(p + 2));
      out.portIdA = p[4];
      out.portIdB = p[5];
      return DecodeStatus::Ok;
  }
  return DecodeStatus::InvalidValue;
}

DecodeStatus decodeGenericError(const MessageView& message, GenericErrorMessage& out) {
  const DecodeStatus status = check(message, MessageType::GenericError, 2);
  if (status != DecodeStatus::Ok) return status;
  out.command = static_cast<MessageType>(message.payload.data[0]);
  out.code = static_cast<ErrorCode>(message.payload.data[1]);
  return DecodeStatus::Ok;
}

DecodeStatus decodePortInformation(const MessageView& message, PortInformationMessage& out) {
  const DecodeStatus status = check(message, MessageType::PortInformation, 2);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out = PortInformationMessage();
  out.portId = p[0];
  out.type = static_cast<PortInformationType>(p[1]);
  if (out.type == PortInformationType::ModeInfo) {
    if (message.payload.size < 8) return DecodeStatus::Truncated;
    out.capabilities = p[2];
    out.modeCount = p[3];
    out.inputModes = readUInt16(p + 4);
    out.outputModes = readUInt16(p + 6);
    return DecodeStatus::Ok;
  }
  if (out.type == PortInformationType::PossibleModeCombinations) {
    const ByteView list = skip(message.payload, 2);
    if (list.size == 0 || list.size % 2 != 0) return DecodeStatus::Truncated;
    uint16_t combination;
    while (out.combinationCount < kMaxModeCombinations &&
           list.getUInt16(2u * out.combinationCount, combination) && combination != 0) {
      out.combinations[out.combinationCount++] = combination;
    }
    return DecodeStatus::Ok;
  }
  // PortValue requests are answered with a Port Value message (3.20.).
  return DecodeStatus::InvalidValue;
}

size_t ValueFormat::valueSize() const {
  switch (datasetType) {
    case DatasetType::Bits8:
      return datasetCount;
    case DatasetType::Bits16:
      return 2u * datasetCount;
    case DatasetType::Bits32:
    case DatasetType::Float:
      return 4u * datasetCount;
  }
  return 0;
}

DecodeStatus decodePortModeInformation(const MessageView& message,
                                       PortModeInformationMessage& out) {
  const DecodeStatus status = check(message, MessageType::PortModeInformation, 3);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out = PortModeInformationMessage();
  out.portId = p[0];
  out.mode = p[1];
  out.type = static_cast<ModeInformationType>(p[2]);

  const ByteView info = skip(message.payload, 3);
  switch (out.type) {
    case ModeInformationType::Name:
      if (info.size == 0) return DecodeStatus::Truncated;
      return info.getString(out.name, sizeof(out.name)) ? DecodeStatus::Ok
                                                        : DecodeStatus::InvalidValue;
    case ModeInformationType::Symbol:
      if (info.size == 0) return DecodeStatus::Truncated;
      return info.getString(out.symbol, sizeof(out.symbol)) ? DecodeStatus::Ok
                                                            : DecodeStatus::InvalidValue;
    case ModeInformationType::Raw:
    case ModeInformationType::Percent:
    case ModeInformationType::Si:
      if (info.size < 8) return DecodeStatus::Truncated;
      out.range.min = readFloat(info.data);
      out.range.max = readFloat(info.data + 4);
      return DecodeStatus::Ok;
    case ModeInformationType::Mapping:
      // 3.25.1. lists the input side first; it does not state the byte order explicitly.
      if (info.size < 2) return DecodeStatus::Truncated;
      out.inputMapping = info.data[0];
      out.outputMapping = info.data[1];
      return DecodeStatus::Ok;
    case ModeInformationType::MotorBias:
      if (info.size < 1) return DecodeStatus::Truncated;
      out.motorBias = info.data[0];
      return DecodeStatus::Ok;
    case ModeInformationType::CapabilityBits:
      if (info.size < sizeof(out.capabilityBits)) return DecodeStatus::Truncated;
      memcpy(out.capabilityBits, info.data, sizeof(out.capabilityBits));
      return DecodeStatus::Ok;
    case ModeInformationType::ValueFormat:
      if (info.size < 4) return DecodeStatus::Truncated;
      out.valueFormat.datasetCount = info.data[0];
      out.valueFormat.datasetType = static_cast<DatasetType>(info.data[1]);
      out.valueFormat.figures = info.data[2];
      out.valueFormat.decimals = info.data[3];
      return DecodeStatus::Ok;
  }
  return DecodeStatus::InvalidValue;
}

DecodeStatus decodePortValue(const MessageView& message, PortValueMessage& out) {
  const DecodeStatus status = check(message, MessageType::PortValueSingle, 2);
  if (status != DecodeStatus::Ok) return status;
  out.portId = message.payload.data[0];
  out.value = skip(message.payload, 1);
  return DecodeStatus::Ok;
}

PortValueReader::PortValueReader(const MessageView& message) {
  if (message.type == MessageType::PortValueSingle) rest_ = message.payload;
}

bool PortValueReader::peekPort(uint8_t& portId) const { return rest_.getUInt8(0, portId); }

bool PortValueReader::next(size_t valueSize, PortValueMessage& out) {
  if (valueSize == 0 || !rest_.has(1, valueSize)) return false;
  out.portId = rest_.data[0];
  out.value.data = rest_.data + 1;
  out.value.size = valueSize;
  rest_ = skip(rest_, 1 + valueSize);
  return true;
}

DecodeStatus decodePortInputFormat(const MessageView& message, PortInputFormatMessage& out) {
  const DecodeStatus status = check(message, MessageType::PortInputFormatSingle, 7);
  if (status != DecodeStatus::Ok) return status;
  const uint8_t* p = message.payload.data;
  out.portId = p[0];
  out.mode = p[1];
  out.deltaInterval = readUInt32(p + 2);
  out.notify = p[6] != 0;
  return DecodeStatus::Ok;
}

DecodeStatus decodePortFeedback(const MessageView& message, PortFeedbackMessage& out) {
  const DecodeStatus status = check(message, MessageType::PortOutputCommandFeedback, 2);
  if (status != DecodeStatus::Ok) return status;
  if (message.payload.size % 2 != 0) return DecodeStatus::Truncated;
  out.entries = message.payload;
  return DecodeStatus::Ok;
}

}  // namespace lwp3
