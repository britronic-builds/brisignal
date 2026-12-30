// Helpers shared by the test suites.
#pragma once

#include <BriSignal.h>
#include <unity.h>

#include <initializer_list>
#include <vector>

using Bytes = std::vector<uint8_t>;

// Copies the bytes to the heap in their exact size, so that the address sanitizer reports
// any read beyond the end of a message.
inline Bytes bytes(std::initializer_list<int> values) {
  Bytes result;
  for (int value : values) result.push_back(static_cast<uint8_t>(value));
  return result;
}

inline void assertBytes(const Bytes& expected, const uint8_t* actual, size_t size, int line) {
  UNITY_TEST_ASSERT_EQUAL_UINT(expected.size(), size, line, "message size");
  UNITY_TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), actual, expected.size(), line, "bytes");
}
#define ASSERT_BYTES(expected, actual, size) assertBytes(expected, actual, size, __LINE__)

#define ASSERT_STATUS(expected, actual) \
  TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual))
#define ASSERT_OK(actual) ASSERT_STATUS(lwp3::DecodeStatus::Ok, actual)
#define ASSERT_ENUM(expected, actual) \
  TEST_ASSERT_EQUAL_HEX(static_cast<unsigned>(expected), static_cast<unsigned>(actual))

// Parses the header and runs one of the decoders.
template <typename Message>
lwp3::DecodeStatus decode(lwp3::DecodeStatus (*decoder)(const lwp3::MessageView&, Message&),
                          const Bytes& data, Message& out) {
  lwp3::MessageView view;
  const lwp3::DecodeStatus status = lwp3::parseMessage(data.data(), data.size(), view);
  return status == lwp3::DecodeStatus::Ok ? decoder(view, out) : status;
}

// Shortens a message in both ways: cut off during transmission (length field unchanged) and
// with a consistent but too small length field. Every size below `minSize` has to be
// rejected.
template <typename Message>
void assertRejectsShorter(lwp3::DecodeStatus (*decoder)(const lwp3::MessageView&, Message&),
                          const Bytes& data, size_t minSize) {
  for (size_t size = 0; size < data.size(); ++size) {
    Bytes cut(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(size));
    Message out;
    ASSERT_STATUS(lwp3::DecodeStatus::Truncated, decode(decoder, cut, out));
  }
  for (size_t size = 3; size < minSize; ++size) {
    Bytes shorter(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(size));
    shorter[0] = static_cast<uint8_t>(size);
    Message out;
    ASSERT_STATUS(lwp3::DecodeStatus::Truncated, decode(decoder, shorter, out));
  }
}

template <typename Message>
void assertRejectsWrongType(lwp3::DecodeStatus (*decoder)(const lwp3::MessageView&, Message&),
                            Bytes data) {
  data[2] = 0x7E;  // not assigned in 3.3.
  Message out;
  ASSERT_STATUS(lwp3::DecodeStatus::WrongType, decode(decoder, data, out));
}
