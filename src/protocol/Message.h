// SPDX-License-Identifier: GPL-3.0-only
//
// Common message header (3.1.) and message length encoding (3.2.).
#pragma once

#include "Bytes.h"
#include "Constants.h"

namespace lwp3 {

enum class DecodeStatus : uint8_t {
  Ok,
  Truncated,      // fewer bytes than the header or the message format requires
  InvalidLength,  // the length field contradicts the number of received bytes
  WrongType,      // the message is not of the type the decoder expects
  InvalidValue,   // a field that determines the message format has an unknown value
};

struct MessageView {
  uint8_t hubId = 0;  // 3.1.: currently always 0
  MessageType type{};
  ByteView payload;  // everything after the common header
};

// 3.2.: the largest length that fits into two bytes (7 + 8 bits).
constexpr size_t kMaxMessageLength = 0x7FFF;

// Parses the common header. `size` has to be the size of exactly one message, i.e. of one
// GATT notification. `out` is only written on success and refers to `data`.
DecodeStatus parseMessage(const uint8_t* data, size_t size, MessageView& out);

// Writes a message with an arbitrary payload. Returns the total number of bytes, or 0 if
// the message does not fit into `capacity`. `out` must not overlap `payload`.
size_t encodeMessage(MessageType type, const uint8_t* payload, size_t payloadSize, uint8_t* out,
                     size_t capacity);

// Writes only the header of a message whose payload is `payloadSize` bytes long. Returns
// the header size, or 0 if the whole message does not fit into `capacity`.
size_t encodeHeader(MessageType type, size_t payloadSize, uint8_t* out, size_t capacity);

}  // namespace lwp3
