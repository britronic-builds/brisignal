// SPDX-License-Identifier: GPL-3.0-only
#include "Encoder.h"

namespace lwp3 {

size_t encodeHubProperty(HubProperty property, HubPropertyOperation operation,
                         const uint8_t* payload, size_t payloadSize, uint8_t* out,
                         size_t capacity) {
  if (payload == nullptr && payloadSize > 0) return 0;
  if (payloadSize > kMaxMessageLength) return 0;
  // 3.4.2. Hub Property Message Format
  const size_t header = encodeHeader(MessageType::HubProperties, 2 + payloadSize, out, capacity);
  if (header == 0) return 0;
  out[header] = static_cast<uint8_t>(property);
  out[header + 1] = static_cast<uint8_t>(operation);
  if (payloadSize > 0) memcpy(out + header + 2, payload, payloadSize);
  return header + 2 + payloadSize;
}

size_t encodeSetHubName(const char* name, uint8_t* out, size_t capacity) {
  if (name == nullptr) return 0;
  size_t length = 0;
  while (length <= kMaxHubNameLength && name[length] != '\0') ++length;
  if (length == 0 || length > kMaxHubNameLength) return 0;
  return encodeHubProperty(HubProperty::AdvertisingName, HubPropertyOperation::Set,
                           reinterpret_cast<const uint8_t*>(name), length, out, capacity);
}

size_t encodeHubAction(HubAction action, uint8_t* out, size_t capacity) {
  // 3.5.1. Hub Action Message Format
  const uint8_t payload[] = {static_cast<uint8_t>(action)};
  return encodeMessage(MessageType::HubActions, payload, sizeof(payload), out, capacity);
}

size_t encodeHubAlert(HubAlert alert, HubAlertOperation operation, uint8_t* out, size_t capacity) {
  // Updates carry an additional status byte and are only sent by hubs.
  if (operation == HubAlertOperation::Update) return 0;
  // 3.6.1. Hub Alert Message Format
  const uint8_t payload[] = {static_cast<uint8_t>(alert), static_cast<uint8_t>(operation)};
  return encodeMessage(MessageType::HubAlerts, payload, sizeof(payload), out, capacity);
}

size_t encodePortInformationRequest(uint8_t portId, PortInformationType type, uint8_t* out,
                                    size_t capacity) {
  // 3.20.1. Port Information Request Format
  const uint8_t payload[] = {portId, static_cast<uint8_t>(type)};
  return encodeMessage(MessageType::PortInformationRequest, payload, sizeof(payload), out,
                       capacity);
}

size_t encodePortModeInformationRequest(uint8_t portId, uint8_t mode, ModeInformationType type,
                                        uint8_t* out, size_t capacity) {
  // 3.21.1. Port Mode Information Request Format
  const uint8_t payload[] = {portId, mode, static_cast<uint8_t>(type)};
  return encodeMessage(MessageType::PortModeInformationRequest, payload, sizeof(payload), out,
                       capacity);
}

size_t encodePortInputFormatSetup(uint8_t portId, uint8_t mode, uint32_t deltaInterval, bool notify,
                                  uint8_t* out, size_t capacity) {
  // 3.22.1. Format of Port Input Format Setup (Single)
  uint8_t payload[7];
  payload[0] = portId;
  payload[1] = mode;
  writeUInt32(payload + 2, deltaInterval);
  payload[6] = notify ? 1 : 0;
  return encodeMessage(MessageType::PortInputFormatSetupSingle, payload, sizeof(payload), out,
                       capacity);
}

size_t encodeWriteDirectModeData(uint8_t portId, Startup startup, Completion completion,
                                 uint8_t mode, const uint8_t* data, size_t dataSize, uint8_t* out,
                                 size_t capacity) {
  if (data == nullptr && dataSize > 0) return 0;
  if (dataSize > kMaxMessageLength) return 0;
  // 3.31.1. Port Output Command Format, followed by the mode (3.34.1.)
  const size_t header = encodeHeader(MessageType::PortOutputCommand, 4 + dataSize, out, capacity);
  if (header == 0) return 0;
  uint8_t* body = out + header;
  body[0] = portId;
  body[1] = static_cast<uint8_t>(static_cast<uint8_t>(startup) | static_cast<uint8_t>(completion));
  body[2] = static_cast<uint8_t>(OutputSubCommand::WriteDirectModeData);
  body[3] = mode;
  if (dataSize > 0) memcpy(body + 4, data, dataSize);
  return header + 4 + dataSize;
}

size_t encodeStartPower(uint8_t portId, Startup startup, Completion completion, int8_t power,
                        uint8_t* out, size_t capacity) {
  if ((power < -100 || power > 100) && power != kPowerBrake) return 0;
  const uint8_t data[] = {static_cast<uint8_t>(power)};
  return encodeWriteDirectModeData(portId, startup, completion, kStartPowerMode, data, sizeof(data),
                                   out, capacity);
}

}  // namespace lwp3
