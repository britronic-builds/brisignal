// SPDX-License-Identifier: GPL-3.0-only
//
// Human-readable output of messages for logs. Not needed to control a hub.
#pragma once

#include "../protocol/Constants.h"
#include "../protocol/Message.h"

namespace lwp3 {

// Names from the documentation; nullptr for a value without a name.
const char* messageTypeName(MessageType type);
const char* ioTypeName(IoType type);
const char* hubPropertyName(HubProperty property);
const char* errorCodeName(ErrorCode code);
const char* decodeStatusName(DecodeStatus status);

// Writes the bytes as "0A 1B 2C". Both functions write a zero-terminated text, which is cut off
// if it exceeds `capacity`, and return its length.
size_t formatHex(const uint8_t* data, size_t size, char* out, size_t capacity);
// Describes the content of a message, or why it cannot be decoded.
size_t formatMessage(const uint8_t* data, size_t size, char* out, size_t capacity);

}  // namespace lwp3
