// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace lwp3 {

// Multi-byte values are little endian on the wire, independent of the host.

inline uint16_t readUInt16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

inline uint32_t readUInt32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

inline float readFloat(const uint8_t* p) {
  static_assert(sizeof(float) == 4, "IEEE 754 single precision expected");
  const uint32_t bits = readUInt32(p);
  float value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

inline void writeUInt16(uint8_t* p, uint16_t value) {
  p[0] = static_cast<uint8_t>(value);
  p[1] = static_cast<uint8_t>(value >> 8);
}

inline void writeUInt32(uint8_t* p, uint32_t value) {
  writeUInt16(p, static_cast<uint16_t>(value));
  writeUInt16(p + 2, static_cast<uint16_t>(value >> 16));
}

inline void writeFloat(uint8_t* p, float value) {
  uint32_t bits;
  memcpy(&bits, &value, sizeof(bits));
  writeUInt32(p, bits);
}

// Non-owning view of received bytes. It is only valid as long as the buffer it was
// decoded from; copy the data to keep it beyond a callback.
//
// The getters return false and leave `out` untouched if the value would exceed the view.
struct ByteView {
  const uint8_t* data = nullptr;
  size_t size = 0;

  bool has(size_t offset, size_t count) const { return offset <= size && count <= size - offset; }

  bool getUInt8(size_t offset, uint8_t& out) const {
    if (!has(offset, 1)) return false;
    out = data[offset];
    return true;
  }
  bool getInt8(size_t offset, int8_t& out) const {
    if (!has(offset, 1)) return false;
    out = static_cast<int8_t>(data[offset]);
    return true;
  }
  bool getUInt16(size_t offset, uint16_t& out) const {
    if (!has(offset, 2)) return false;
    out = readUInt16(data + offset);
    return true;
  }
  bool getInt16(size_t offset, int16_t& out) const {
    if (!has(offset, 2)) return false;
    out = static_cast<int16_t>(readUInt16(data + offset));
    return true;
  }
  bool getUInt32(size_t offset, uint32_t& out) const {
    if (!has(offset, 4)) return false;
    out = readUInt32(data + offset);
    return true;
  }
  bool getInt32(size_t offset, int32_t& out) const {
    if (!has(offset, 4)) return false;
    out = static_cast<int32_t>(readUInt32(data + offset));
    return true;
  }
  bool getFloat(size_t offset, float& out) const {
    if (!has(offset, 4)) return false;
    out = readFloat(data + offset);
    return true;
  }

  // Copies the view as zero-terminated text, stopping at the first NUL byte. Returns
  // false, with an empty string in `out`, if text and terminator exceed `capacity`.
  bool getString(char* out, size_t capacity) const {
    if (capacity == 0) return false;
    size_t length = 0;
    while (length < size && data[length] != 0) ++length;
    out[0] = '\0';
    if (length >= capacity) return false;
    if (length > 0) memcpy(out, data, length);
    out[length] = '\0';
    return true;
  }
};

}  // namespace lwp3
