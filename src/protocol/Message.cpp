// SPDX-License-Identifier: GPL-3.0-only
#include "Message.h"

namespace lwp3 {

namespace {
constexpr uint8_t kLongLengthFlag = 0x80;  // 3.2.
constexpr size_t kMaxShortLength = 127;    // 3.2.
constexpr size_t kShortHeaderSize = 3;     // 3.1.: length, hub ID, message type
constexpr size_t kLongHeaderSize = 4;
}  // namespace

DecodeStatus parseMessage(const uint8_t* data, size_t size, MessageView& out) {
  if (data == nullptr || size == 0) return DecodeStatus::Truncated;

  size_t length = data[0];
  size_t headerSize = kShortHeaderSize;
  if (data[0] & kLongLengthFlag) {
    if (size < 2) return DecodeStatus::Truncated;
    // 3.2.: 0x80 0x01 = 128, 0x81 0x01 = 129
    length = (data[0] & 0x7Fu) | (static_cast<size_t>(data[1]) << 7);
    headerSize = kLongHeaderSize;
  }

  if (length < headerSize) return DecodeStatus::InvalidLength;
  if (size < length) return DecodeStatus::Truncated;
  if (size > length) return DecodeStatus::InvalidLength;

  out.hubId = data[headerSize - 2];
  out.type = static_cast<MessageType>(data[headerSize - 1]);
  out.payload.data = data + headerSize;
  out.payload.size = length - headerSize;
  return DecodeStatus::Ok;
}

size_t encodeHeader(MessageType type, size_t payloadSize, uint8_t* out, size_t capacity) {
  if (out == nullptr || payloadSize > kMaxMessageLength - kLongHeaderSize) return 0;

  // The length counts the whole message, including the length field itself.
  const bool isLong = payloadSize + kShortHeaderSize > kMaxShortLength;
  const size_t headerSize = isLong ? kLongHeaderSize : kShortHeaderSize;
  const size_t length = headerSize + payloadSize;
  if (length > capacity) return 0;

  if (isLong) {
    out[0] = static_cast<uint8_t>(kLongLengthFlag | (length & 0x7F));
    out[1] = static_cast<uint8_t>(length >> 7);
  } else {
    out[0] = static_cast<uint8_t>(length);
  }
  out[headerSize - 2] = 0x00;  // 3.1.: hub ID, always 0
  out[headerSize - 1] = static_cast<uint8_t>(type);
  return headerSize;
}

size_t encodeMessage(MessageType type, const uint8_t* payload, size_t payloadSize, uint8_t* out,
                     size_t capacity) {
  if (payload == nullptr && payloadSize > 0) return 0;
  const size_t headerSize = encodeHeader(type, payloadSize, out, capacity);
  if (headerSize == 0) return 0;
  if (payloadSize > 0) memcpy(out + headerSize, payload, payloadSize);
  return headerSize + payloadSize;
}

}  // namespace lwp3
