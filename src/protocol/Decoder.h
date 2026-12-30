// SPDX-License-Identifier: GPL-3.0-only
//
// Decoders for messages received from a hub.
//
// Usage: parseMessage() reads the common header, then the decoder for MessageView::type is
// called. Every decoder checks the message type and never reads beyond the payload.
//
// - `out` is only meaningful if DecodeStatus::Ok is returned.
// - Structs with a ByteView refer to the received buffer and share its lifetime.
// - Bytes behind the documented fields of a fixed-size message are ignored, so that later
//   protocol versions can append fields.
#pragma once

#include "Message.h"

namespace lwp3 {

// 3.4.6. Version Number Encoding: 0MMM mmmm BBBB BBBB bbbb bbbb bbbb bbbb (BCD)
struct Version {
  uint8_t majorVersion = 0;
  uint8_t minorVersion = 0;
  uint8_t bugfix = 0;
  uint16_t build = 0;
};

Version decodeVersion(uint32_t raw);

// 3.4.7. LWP Version Number Encoding: MMMM MMMM mmmm mmmm (BCD)
struct LwpVersion {
  uint8_t majorVersion = 0;
  uint8_t minorVersion = 0;
};

LwpVersion decodeLwpVersion(uint16_t raw);

// 3.4. Hub Properties [0x01]. The format of `value` depends on `property`, see HubProperty.
struct HubPropertyMessage {
  HubProperty property{};
  HubPropertyOperation operation{};
  ByteView value;

  // For FwVersion and HwVersion; false if the value is too short.
  bool getVersion(Version& out) const;
};

DecodeStatus decodeHubProperty(const MessageView& message, HubPropertyMessage& out);

// 3.5. Hub Actions [0x02]
struct HubActionMessage {
  HubAction action{};
};

DecodeStatus decodeHubAction(const MessageView& message, HubActionMessage& out);

// 3.6. Hub Alerts [0x03]
struct HubAlertMessage {
  HubAlert alert{};
  HubAlertOperation operation{};
  bool active = false;  // only set by HubAlertOperation::Update
};

DecodeStatus decodeHubAlert(const MessageView& message, HubAlertMessage& out);

// 3.7. Hub Attached I/O [0x04]
struct AttachedIoMessage {
  uint8_t portId = 0;
  IoEvent event{};
  IoType ioType{};           // Attached and AttachedVirtual
  Version hardwareRevision;  // Attached
  Version softwareRevision;  // Attached
  uint8_t portIdA = 0;       // AttachedVirtual
  uint8_t portIdB = 0;       // AttachedVirtual
};

DecodeStatus decodeAttachedIo(const MessageView& message, AttachedIoMessage& out);

// 3.8. Generic Error Messages [0x05]
struct GenericErrorMessage {
  MessageType command{};  // the message that caused the error
  ErrorCode code{};
};

DecodeStatus decodeGenericError(const MessageView& message, GenericErrorMessage& out);

// 3.24. Port Information [0x43]
struct PortInformationMessage {
  uint8_t portId = 0;
  PortInformationType type{};

  // PortInformationType::ModeInfo
  uint8_t capabilities = 0;  // see PortCapability
  uint8_t modeCount = 0;
  uint16_t inputModes = 0;   // bit n = mode n
  uint16_t outputModes = 0;  // bit n = mode n

  // PortInformationType::PossibleModeCombinations, without the terminating 0 (3.23.3.)
  uint8_t combinationCount = 0;
  uint16_t combinations[kMaxModeCombinations] = {};  // bit n = mode n
};

DecodeStatus decodePortInformation(const MessageView& message, PortInformationMessage& out);

// 3.25.1. Range of a mode in one of the units raw, percent or SI
struct ValueRange {
  float min = 0;
  float max = 0;
};

// 3.26.2. Value Format
struct ValueFormat {
  uint8_t datasetCount = 0;
  DatasetType datasetType{};
  uint8_t figures = 0;
  uint8_t decimals = 0;

  // Size of one complete value in bytes, or 0 for an unknown dataset type.
  size_t valueSize() const;
};

// 3.25. Port Mode Information [0x44]. Only the field that belongs to `type` is set.
struct PortModeInformationMessage {
  uint8_t portId = 0;
  uint8_t mode = 0;
  ModeInformationType type{};

  char name[kMaxModeNameLength + 1] = {};
  ValueRange range;  // Raw, Percent and Si
  char symbol[kMaxModeSymbolLength + 1] = {};
  uint8_t inputMapping = 0;        // see ModeMapping
  uint8_t outputMapping = 0;       // see ModeMapping
  uint8_t motorBias = 0;           // percent
  uint8_t capabilityBits[6] = {};  // as transmitted, most significant byte first
  ValueFormat valueFormat;
};

DecodeStatus decodePortModeInformation(const MessageView& message, PortModeInformationMessage& out);

// 3.26. Port Value (Single) [0x45]. The size and type of `value` depend on the value format
// of the active mode (ModeInformationType::ValueFormat).
struct PortValueMessage {
  uint8_t portId = 0;
  ByteView value;
};

// Decodes a message with the value of one port, which is what hubs send for a subscription.
DecodeStatus decodePortValue(const MessageView& message, PortValueMessage& out);

// 3.26. also allows several ports in one message. The boundaries are only known to a caller
// that knows the value format of each port:
//
//   PortValueReader reader(message);
//   uint8_t portId;
//   while (reader.peekPort(portId) && reader.next(sizeOfValue(portId), value)) { ... }
class PortValueReader {
 public:
  explicit PortValueReader(const MessageView& message);

  // Port ID of the next value; false at the end of the message.
  bool peekPort(uint8_t& portId) const;
  // Reads the next value; false if less than `valueSize` bytes are left.
  bool next(size_t valueSize, PortValueMessage& out);

 private:
  ByteView rest_;
};

// 3.28. Port Input Format (Single) [0x47]
struct PortInputFormatMessage {
  uint8_t portId = 0;
  uint8_t mode = 0;
  uint32_t deltaInterval = 0;
  bool notify = false;
};

DecodeStatus decodePortInputFormat(const MessageView& message, PortInputFormatMessage& out);

// 3.38. Port Output Command Feedback [0x82], one entry per port
struct PortFeedback {
  uint8_t portId = 0;
  uint8_t flags = 0;  // see PortFeedbackFlag

  bool has(PortFeedbackFlag flag) const { return hasFlag(flags, flag); }
};

struct PortFeedbackMessage {
  ByteView entries;

  size_t count() const { return entries.size / 2; }
  // `index` has to be less than count().
  PortFeedback at(size_t index) const {
    PortFeedback feedback;
    feedback.portId = entries.data[2 * index];
    feedback.flags = entries.data[2 * index + 1];
    return feedback;
  }
};

DecodeStatus decodePortFeedback(const MessageView& message, PortFeedbackMessage& out);

}  // namespace lwp3
